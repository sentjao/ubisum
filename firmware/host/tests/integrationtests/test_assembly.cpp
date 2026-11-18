// The real StateMachine inside the real EventLoop (assembly/Assembly.h).
//
// The machine's logic is proven by the unit tests; these prove the wiring:
// that events reach the machine through their ports and the round-robin walk,
// that timer notices are born in the timer service and not in a test, that the
// loop's sleep decisions agree with the machine's position, and that "busy"
// and the insurance write work across the seam.
//
//   1. Start: binding and a reset restore Guard; HELLO, HEARTBEAT a full
//      interval away, and the loop sleeps until it.
//   2. A HEARTBEAT through the whole chain: deep sleep, the RTC table, the
//      timer service's start(), the timer port, the loop, the cell.
//   3. Busy through ActivitySource: the machine has no search, yet a KeySearch
//      operation still open keeps the loop awake; its end lets it sleep.
//   4. The insurance write before sleep, after a failed write in a transition.
//   5. Every cell of the spec's matrix (MatrixSibylla.h) through the loop,
//      Depleted included -- a command there stops at the command processor's
//      gate -- and a stale timer notice stopped before the cell.
//   6. Commands through the loop: the walk's order, one command per pass, the
//      commands' data before the cell.

#include "MatrixOutcome.h"
#include "MatrixSibylla.h"
#include "assembly/Assembly.h"
#include "assembly/RigTime.h"
#include "assembly/World.h"
#include "commands/ReplyCommand.h"
#include "commands/TestCommandData.h"
#include "core/StartInfo.h"
#include "core/loop/SleepPolicy.h"
#include "core/loop/TimerTableData.h"
#include "loop/FakeFaultSink.h"
#include "services/FakeCommPolicy.h"
#include "services/FakeSnapshotStore.h"
#include <gtest/gtest.h>

#include <atomic>
#include <cctype>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;
using namespace ubisum::sibylla;

namespace {

constexpr uint64_t kSec = kAsmSec;

std::unique_ptr<Assembly> boot(World& w, StartInfo info, Assembly::Options o = {}) {
    return std::make_unique<Assembly>(w, info, o);
}

}  // namespace

// --- 1. Start ----------------------------------------------------------------

// A new device is bound: Guard, HELLO, and the loop sleeps until the HEARTBEAT.
// Then a reset: Guard again from NVS, a new HELLO, the HEARTBEAT a full
// interval from now -- the RTC table was lost and nothing else is armed.
TEST(Assembly, StartBindingThenResetRestoresGuard) {
    World w;
    {
        auto a = boot(w, Assembly::fresh());
        a->post(Event::createBindingComplete());
        const std::optional<SleepPlan> p = a->settle();
        a->expectPosition(State::Guard, Movement::Stopped);
        EXPECT_EQ(a->countOf(MessageType::Hello), 1);
        ASSERT_TRUE(p.has_value()) << "Guard sleeps";
        EXPECT_EQ(p->reason(), SleepReason::Regular);
        ASSERT_TRUE(p->wakeAtUs().has_value());
        EXPECT_EQ(*p->wakeAtUs(), w.clock.now + FakeCommPolicy::kHeartbeatUs);
        EXPECT_TRUE(a->last.closeAndCheck(*p));
    }

    w.clock.now += 3600 * kSec;
    w.loseRtc();
    auto b = boot(w, Assembly::resetInfo());
    const std::optional<SleepPlan> p = b->settle();
    b->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(b->countOf(MessageType::Hello), 2);
    EXPECT_EQ(b->countOf(MessageType::Heartbeat), 0) << "HELLO replaces it";
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->reason(), SleepReason::Regular);
    EXPECT_EQ(*p->wakeAtUs(), w.clock.now + FakeCommPolicy::kHeartbeatUs);
    b->expectNothingDueLeft();
    EXPECT_TRUE(b->faults.records.empty());
}

// --- 2. A timer through the chain -------------------------------------------

// Guard sleeps until the HEARTBEAT; the RTC alarm wakes it. The deadline lives
// only in the RTC table: start() of the timer service lays it into the port,
// the loop takes it, the cell sends it and re-arms a full interval from the
// handling; the loop sleeps until the next one.
TEST(Assembly, HeartbeatAfterDeepSleepWake) {
    World w;
    std::optional<SleepPlan> p;
    {
        auto a = boot(w, Assembly::fresh());
        a->toGuard();
        p = a->settle();
        ASSERT_TRUE(p.has_value());
        ASSERT_TRUE(a->last.closeAndCheck(*p));
    }
    const int sessions = w.outbox.sessions;

    w.clock.now = *p->wakeAtUs();     // Asleep until the alarm.
    auto b = boot(w, Assembly::deepSleepWake());
    EXPECT_TRUE(b->tport.contains(TimerType::Heartbeat)) << "start() lays out what expired";
    const std::optional<SleepPlan> q = b->settle();

    EXPECT_EQ(b->timerTap[TimerType::Heartbeat], 1);
    EXPECT_EQ(b->countOf(MessageType::Heartbeat), 1);
    EXPECT_EQ(w.outbox.sessions, sessions + 1);
    b->expectPosition(State::Guard, Movement::Stopped);
    ASSERT_TRUE(b->ts.isArmed(TimerType::Heartbeat));
    ASSERT_TRUE(q.has_value());
    EXPECT_EQ(q->reason(), SleepReason::Regular);
    EXPECT_EQ(*q->wakeAtUs(), w.clock.now + FakeCommPolicy::kHeartbeatUs);
    EXPECT_TRUE(b->last.closeAndCheck(*q));
    EXPECT_TRUE(b->faults.records.empty());
}

// --- 3. Busy through ActivitySource (A4) -------------------------------------

// Guard, where deep sleep is allowed, and the machine has no search. A KeySearch
// operation of the service is still open on its own thread (a scan winding
// down after a cancel). The loop does not ask the machine about the search:
// it sees the operation through the registry and waits. The end of the
// operation rings the loop, and it sleeps.
TEST(Assembly, OpenKeySearchOperationKeepsTheLoopAwake) {
    World w;
    Assembly::Options o;
    o.threaded = true;
    auto a = boot(w, Assembly::fresh(), o);
    a->post(Event::createBindingComplete());
    const std::optional<SleepPlan> first = a->loop.runUntilSleep();
    ASSERT_TRUE(first.has_value()) << "nothing busy: Guard sleeps at once";
    a->expectPosition(State::Guard, Movement::Stopped);
    ASSERT_EQ(a->sm.fields().authOp, 0u) << "the machine has no search";

    std::thread service([&] { a->auth.holdOperationOpen(); });
    a->auth.waitUntilOpen();
    ASSERT_TRUE(a->auth.busy());

    std::atomic<bool> planned{false};
    std::optional<SleepPlan> second;
    std::thread loop([&] {
        second = a->loop.runUntilSleep();
        planned = true;
    });
    for (int i = 0; i < 2000 && !a->hostWake.waiting; ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_TRUE(a->hostWake.waiting.load()) << "the loop should wait for the operation";
    EXPECT_FALSE(planned.load()) << "the loop planned a sleep with an operation open";

    a->auth.release();
    service.join();
    loop.join();

    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->reason(), SleepReason::Regular);
    EXPECT_TRUE(a->hostWake.wokeByRing.load()) << "the end of the operation rings the loop (J4)";
    EXPECT_FALSE(a->auth.busy());
}

// --- 4. The insurance write before sleep (A5a) ------------------------------

// Trip/Stopped -> Autosleep -> Guard: the transition's snapshot write fails.
// Before the sleep the loop calls persistIfChanged(): the Guard snapshot is
// written. The next sleep with nothing changed writes nothing.
TEST(Assembly, InsuranceWriteAfterAFailedTransitionWrite) {
    World w;
    auto a = boot(w, Assembly::fresh());
    a->toTripStopped();
    a->expectPosition(State::Trip, Movement::Stopped);
    const int writes = w.nvs.writes;
    w.nvs.failNext = 1;

    const std::optional<SleepPlan> p = a->advance(60);   // Autosleep.

    a->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(a->count(Counter::PersistFailed), 1u);
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->reason(), SleepReason::Regular);
    EXPECT_EQ(w.nvs.writes, writes + 1) << "the insurance write before sleep";
    ASSERT_TRUE(w.nvs.stored.has_value());
    EXPECT_EQ(w.nvs.stored->position->state, State::Guard);
    EXPECT_TRUE(*w.nvs.stored == a->sm.snapshot());

    const std::optional<SleepPlan> again = a->settle();
    ASSERT_TRUE(again.has_value());
    EXPECT_EQ(w.nvs.writes, writes + 1) << "unchanged: flash wears";
}

// --- 5. The matrix through the loop -------------------------------------------

namespace {

// The plain way to each pair, through the ports.
void reachPair(Assembly& a, Col c)
{
    switch (c) {
        case Col::Setup:          a.settle(); break;
        case Col::Guard:          a.toGuard(); break;
        case Col::CheckMoving:    a.toCheckMoving(); break;
        case Col::CheckStopped:   a.toCheckStopped(); break;
        case Col::TripMoving:     a.toTripMoving(); break;
        case Col::TripStopped:    a.toTripStopped(); break;
        case Col::IncMoving:      a.toIncidentMoving(); break;
        case Col::IncStopped:     a.toIncidentStopped(); break;
        case Col::IncStopped1Min: a.toIncidentStopped1Min(); break;
        case Col::Service:        a.toService(); break;
        case Col::Depleted:       ADD_FAILURE() << "Depleted is not a pair"; break;
    }
}

bool isIncident(Col c)
{
    return c == Col::IncMoving || c == Col::IncStopped || c == Col::IncStopped1Min;
}

// The cells that end a key search act only while one runs.
bool needsSearch(Ev e)
{
    return e == Ev::MovementAllowed || e == Ev::MovementUnverifiable || e == Ev::CheckLimit;
}

// A timer of the machine, armed for now in the timer service: the loop's next
// lay-out puts its notice into the port, the loop delivers it, consume() takes it.
void dueNow(Assembly& a, TimerType t)
{
    a.ts.arm(t, 0);
}

// In an incident the key is searched for only when the bike moves off: stop,
// move off, and come back to the column with the search running.
void toIncidentWithSearch(Assembly& a, Col c)
{
    a.toIncidentStopped();
    a.post(Event::createMotionStarted());
    a.settle();
    if (c == Col::IncMoving)
        return;
    a.post(Event::createMotionStopped());
    a.settle();
    if (c == Col::IncStopped)
        return;
    dueNow(a, TimerType::Still);
    a.settle();
}

// Incident/Moving with a movement not long enough yet: the only position in
// which MovementConfirm has something to confirm.
void toIncidentMovingUnconfirmed(Assembly& a)
{
    a.toGuard();
    a.post(Event::createMotionStarted());
    a.settle();
    a.post(Event::createTamperA());
    a.settle();
}

// The column, reached so that the event can act in it.
void reach(Assembly& a, Col c, Ev e)
{
    if (isIncident(c) && needsSearch(e))
    {
        toIncidentWithSearch(a, c);
    }
    else if (c == Col::IncMoving && e == Ev::MovementConfirm)
    {
        toIncidentMovingUnconfirmed(a);
    }
    else
    {
        reachPair(a, c);
    }
}

// What the event needs before it arrives, apart from the position: a fault
// report finds rows to send.
void prepare(Assembly& a, Ev e)
{
    if (e != Ev::FaultReport)
        return;
    a.recordFault(FaultKind::OperationTimeout, static_cast<uint16_t>(OperationKind::GnssFix));
    a.settle();
}

// The event of a row arrives the way it would on the board: each from its
// own source, a timer from the timer service. A key answer comes from the
// running search, if there is one; otherwise it is a late answer with an old
// number.
void arrive(Assembly& a, Ev e)
{
    if (const std::optional<TimerType> t = timerOf(e))
    {
        dueNow(a, *t);
        return;
    }
    const auto keyAnswer = [&](bool found) {
        if (a.auth.order() == 0)
        {
            a.post(found ? Event::createMovementAllowed(0x7fffffffu, KeyKind::Token, 7)
                         : Event::createMovementUnverifiable(0x7fffffffu));
        }
        else if (found)
        {
            a.auth.answerFound();
        }
        else
        {
            a.auth.answerUnverifiable();
        }
    };
    switch (e) {
        case Ev::BindingComplete:           a.post(Event::createBindingComplete()); return;
        case Ev::MotionStarted:             a.post(Event::createMotionStarted()); return;
        case Ev::MotionStopped:             a.post(Event::createMotionStopped()); return;
        case Ev::MovementAllowed:           keyAnswer(true); return;
        case Ev::MovementUnverifiable:      keyAnswer(false); return;
        case Ev::TamperA:                   a.post(Event::createTamperA()); return;
        case Ev::TamperB:                   a.post(Event::createTamperB()); return;
        case Ev::BatteryReserve:            a.post(Event::createBatteryReserve()); return;
        case Ev::BatteryRecovered:          a.post(Event::createBatteryRecovered()); return;
        case Ev::OtaFinished:               a.post(Event::createOtaFinished(OtaOutcome::Error)); return;
        case Ev::CmdStolen:                 a.command(EventType::CmdStolen); return;
        case Ev::CmdCloseIncident:          a.command(EventType::CmdCloseIncident); return;
        case Ev::CmdSetConfig:              a.command(EventType::CmdSetConfig); return;
        case Ev::CmdOta:                    a.command(EventType::CmdOta); return;
        case Ev::CmdCloseStolen:            a.command(EventType::CmdCloseStolen); return;
        case Ev::CmdRefused:                a.command(EventType::CmdRefused); return;
        case Ev::ExternalPowerConnected:    a.post(Event::createExternalPowerConnected()); return;
        case Ev::ExternalPowerDisconnected: a.post(Event::createExternalPowerDisconnected()); return;
        case Ev::FaultRecorded:
            a.recordFault(FaultKind::OperationTimeout, static_cast<uint16_t>(OperationKind::GnssFix));
            return;
        case Ev::CheckLimit:
        case Ev::TripRecheck:
        case Ev::Autosleep:
        case Ev::ParkingFix:
        case Ev::Heartbeat:
        case Ev::Gnss:
        case Ev::IncidentTx:
        case Ev::Still:
        case Ev::MovementConfirm:
        case Ev::OtaTimeout:
        case Ev::FaultReport:               return;   // Timers: above.
    }
}

Trace traceOf(const Assembly& a)
{
    Trace t;
    t.state = a.sm.state();
    t.movement = a.sm.movement();
    t.power = a.sm.powerMode();
    t.charged = a.sm.reasons().has(StateReason::Charged);
    t.ignored = a.count(Counter::IgnoredEvents);
    t.violations = static_cast<uint32_t>(a.faults.countContract(ContractViolationKind::CommandInDepleted));
    t.commandsInDepleted = a.count(Counter::CommandsInDepleted);
    t.lastCmdSeq = a.sm.lastCmdSeq();
    t.stateEnteredUs = a.sm.fields().stateEnteredUs;
    return t;
}

std::optional<uint64_t> deadlineOf(const Assembly& a, TimerType t)
{
    if (!a.ts.isArmed(t))
        return std::nullopt;
    return a.w.rtc.entries[entryId(t)].deadlineUs;
}

After afterOf(const Assembly& a)
{
    After x;
    x.trace = traceOf(a);
    x.journal = &a.w.journal;
    x.nowUs = a.w.clock.now;
    x.heartbeatDeadlineUs = deadlineOf(a, TimerType::Heartbeat);
    x.faultReportDeadlineUs = deadlineOf(a, TimerType::FaultReport);
    return x;
}

std::string faultsText(const FakeFaultSink& f)
{
    std::string s;
    for (const auto& r : f.records)
    {
        s += std::string(faultName(r.kind)) + "(" + std::to_string(r.detail) + ") ";
    }
    return s;
}

// What the loop decided after the cell must agree with the position: a sleep
// only where the policy allows one, and no staying awake for nothing.
void expectSleepAgrees(const Assembly& a, const std::optional<SleepPlan>& plan)
{
    const bool allowed = deepSleepAllowed(a.sm.state(), a.sm.movement(), a.sm.powerMode(),
                                          a.external.external);
    if (plan)
    {
        EXPECT_EQ(plan->reason(), SleepReason::Regular);
        EXPECT_TRUE(allowed) << "a sleep planned where the position forbids it";
    }
    else if (allowed)
    {
        const std::optional<uint64_t> d = a.ts.nextDeadline();
        EXPECT_TRUE(a.reg.anyBusy() || (d && tooSoonForDeepSleep(*d, a.w.clock.now)))
            << "awake where the position sleeps, with nothing to wait for";
    }
}

void expectSound(const Assembly& a)
{
    EXPECT_EQ(a.faults.count(FaultKind::StateMachineError), 0);
    EXPECT_TRUE(isValidPair(a.sm.state(), a.sm.movement()));
    EXPECT_TRUE(a.sm.reasons().isValidFor(a.sm.state())) << reasonsText(a.sm.reasons());
}

// Depleted: the loop sleeps with every timer cancelled.
void freeze(Assembly& a)
{
    a.post(Event::createBatteryReserve());
    const std::optional<SleepPlan> asleep = a.settle();
    ASSERT_EQ(a.sm.powerMode(), PowerMode::Depleted);
    EXPECT_TRUE(asleep.has_value()) << "Depleted sleeps in any position";
    EXPECT_FALSE(a.ts.nextDeadline().has_value()) << "every timer cancelled";
}

// A command in Depleted never reaches the machine: the command processor's
// gate stops the reply. No event, no outcome, L where it was, the command
// counted, the reply let go. (Should one reach it, the machine records the
// broken contract -- the machine's own matrix proves that cell.)
void expectStoppedAtTheGate(const Assembly& a, const Trace& before, int delivered0,
                            const std::optional<SleepPlan>& plan)
{
    EXPECT_EQ(a.crumb.beginCount, delivered0) << "the command reached the machine";
    EXPECT_EQ(a.sm.lastCmdSeq(), before.lastCmdSeq);
    EXPECT_EQ(a.count(Counter::CommandsInDepleted), before.commandsInDepleted + 1);
    EXPECT_EQ(a.count(Counter::IgnoredEvents), before.ignored);
    EXPECT_EQ(a.sm.powerMode(), PowerMode::Depleted);
    EXPECT_TRUE(a.processor.isIdle()) << "the reply was not let go";
    EXPECT_FALSE(a.w.journal.has("ack(") || a.w.journal.has("nack(")) << a.w.journal.dump();
    EXPECT_TRUE(a.faults.records.empty()) << faultsText(a.faults);
    expectSleepAgrees(a, plan);
}

// One cell: reach the column through the ports, let the row's event arrive,
// run until nothing is left without time passing. `frozenIn` is the pair a
// Depleted column freezes.
void runCell(const Row& row, Col col, Col frozenIn)
{
    World w;
    auto a = boot(w, Assembly::fresh());
    reach(*a, col == Col::Depleted ? frozenIn : col, row.event);
    if (col == Col::Depleted)
    {
        freeze(*a);
    }
    prepare(*a, row.event);
    a->expectNothingDueLeft();
    const Trace before = traceOf(*a);
    const int delivered0 = a->crumb.beginCount;
    w.journal.clear();

    arrive(*a, row.event);
    const std::optional<SleepPlan> plan = a->settle();

    if (col == Col::Depleted && isCommand(row.event))
    {
        expectStoppedAtTheGate(*a, before, delivered0, plan);
        return;
    }
    EXPECT_GT(a->crumb.beginCount, delivered0) << "the loop did not deliver the event";
    const Cell& cell = row.cells[static_cast<int>(col)];
    const std::string first = mismatch(cell.first, row.event, frozenIn, before, afterOf(*a));
    if (cell.isTwoWay())
    {
        const std::string second = mismatch(cell.second, row.event, frozenIn, before, afterOf(*a));
        EXPECT_TRUE(first.empty() || second.empty()) << "neither outcome: " << first << "| " << second;
    }
    else
    {
        EXPECT_TRUE(first.empty()) << first;
        if (cell.first.kind == Outcome::Ign)
        {
            EXPECT_EQ(a->crumb.beginCount, delivered0 + 1) << "an Ign cell led to more events";
        }
    }
    if (isCommand(row.event))
    {
        // Whatever the cell did -- accepted, refused, ignored -- the command
        // processor moved on and let the reply go.
        EXPECT_TRUE(a->processor.isIdle()) << "the reply was not let go";
    }
    expectSound(*a);
    a->expectNothingDueLeft();
    expectSleepAgrees(*a, plan);
    // No cell through the loop causes a fault: the only one a cell may cause,
    // a command in Depleted, stops at the gate above.
    EXPECT_TRUE(a->faults.records.empty()) << faultsText(a->faults);
}

std::string cleanName(std::string s)
{
    for (char& c : s)
    {
        if (!std::isalnum(static_cast<unsigned char>(c)))
        {
            c = '_';
        }
    }
    return s;
}

class MatrixLoop : public ::testing::TestWithParam<std::tuple<int, int>> {};

}  // namespace

TEST_P(MatrixLoop, Cell)
{
    const Col col = static_cast<Col>(std::get<0>(GetParam()));
    const Row& row = kMatrix[std::get<1>(GetParam())];
    if (col != Col::Depleted)
    {
        SCOPED_TRACE(std::string(colName(col)) + " + " + evName(row.event));
        runCell(row, col, col);
        return;
    }
    for (int i = 0; i < kPairCols; ++i)
    {
        const Col frozenIn = static_cast<Col>(i);
        SCOPED_TRACE(std::string(colName(col)) + " + " + evName(row.event) + ", frozen in " + colName(frozenIn));
        runCell(row, col, frozenIn);
    }
}

INSTANTIATE_TEST_SUITE_P(
    Sibylla, MatrixLoop,
    ::testing::Combine(::testing::Range(0, kCols),
                       ::testing::Range(0, static_cast<int>(std::size(kMatrix)))),
    [](const ::testing::TestParamInfo<MatrixLoop::ParamType>& info) {
        const Col col = static_cast<Col>(std::get<0>(info.param));
        const Ev ev = kMatrix[std::get<1>(info.param)].event;
        return cleanName(std::string(colName(col)) + "__" + evName(ev));
    });

// A notice already in the timer port whose entry was cancelled, or re-armed
// for later, before the loop delivers it -- the traffic light: Autosleep due,
// and the bike moved off first. consume() stops it before the cell in every
// column: Ign, no call, and a later deadline stays where it was.
TEST(MatrixLoopNotice, StaleNoticeIsIgnoredBeforeTheCell)
{
    constexpr uint64_t kLaterUs = 3600 * kSec;
    for (size_t t = 0; t < kTimerTypeCount; ++t)
    {
        const auto type = static_cast<TimerType>(t);
        for (int i = 0; i < kCols; ++i)
        {
            for (const bool later : {false, true})
            {
                const Col col = static_cast<Col>(i);
                SCOPED_TRACE(std::string(colName(col)) + " + " + timerName(type) +
                             (later ? ", re-armed for later" : ", cancelled"));
                World w;
                auto a = boot(w, Assembly::fresh());
                if (col == Col::Depleted)
                {
                    a->toGuard();
                    freeze(*a);
                }
                else
                {
                    reachPair(*a, col);
                }
                a->expectNothingDueLeft();
                dueNow(*a, type);
                a->ts.layoutExpired();   // The notice lies in the port.
                ASSERT_TRUE(a->tport.contains(type));
                if (later)
                {
                    a->ts.arm(type, kLaterUs);
                }
                else
                {
                    a->ts.cancel(type);
                }
                const uint64_t deadline = w.clock.now + kLaterUs;
                const Trace before = traceOf(*a);
                const int taken = a->timerTap[type];
                w.journal.clear();

                a->settle();

                EXPECT_EQ(a->timerTap[type], taken + 1) << "the notice was not delivered";
                const std::string m = mismatch(Ign, rowOf(type), col, before, afterOf(*a));
                EXPECT_TRUE(m.empty()) << m;
                EXPECT_EQ(a->ts.isArmed(type), later);
                if (later)
                {
                    EXPECT_EQ(deadlineOf(*a, type), deadline);
                }
            }
        }
    }
}

// A service job that re-arms itself inside the loop's wait rings the loop. The
// virtual-time driver must honour that ring like the board does: the loop
// recomputes its wait instead of the driver jumping to a moment it chose
// before the re-arm. A one-second job over three seconds runs three times and
// never ends up behind its deadline.
TEST(Assembly, JobRearmedInsideTheWaitIsNotSkipped)
{
    World w;
    Assembly::Options options;
    options.externalPower = true;
    options.batteryPeriodUs = kAsmSec;
    Assembly a{w, Assembly::fresh(), options};
    ASSERT_EQ(a.sm.state(), State::Setup);
    const uint64_t begin = w.clock.now;
    a.ts.arm(ServiceTimer::BatteryCheck, 0);
    a.run(3 * kAsmSec);
    EXPECT_GE(a.battery.measurements, 3);
    const std::optional<uint64_t> pending = a.ts.nextLayoutDeadline();
    ASSERT_TRUE(pending.has_value());
    EXPECT_GT(*pending, w.clock.now);
    EXPECT_EQ(w.clock.now, begin + 3 * kAsmSec);
}

// --- 6. Commands through the loop -------------------------------------------

// The ports are walked in their table's order, not in the order the events
// came: the power port, the command processor, the fault port -- though the
// fault came first and the power event last.
TEST(Assembly, PortsAreWalkedInTheTableOrder)
{
    World w;
    auto a = boot(w, Assembly::fresh());
    a->toGuard();
    std::vector<EventType> order;
    a->crumb.onBegin = [&](EventType t, State, Movement, PowerMode) { order.push_back(t); };
    a->recordFault(FaultKind::OperationTimeout, static_cast<uint16_t>(OperationKind::GnssFix));
    a->command(EventType::CmdCloseIncident);
    a->post(Event::createExternalPowerConnected());
    a->settle();
    ASSERT_GE(order.size(), 3u);
    EXPECT_EQ(order[0], EventType::ExternalPowerConnected);
    EXPECT_EQ(order[1], EventType::CmdCloseIncident);
    EXPECT_EQ(order[2], EventType::FaultRecorded);
}

// Two commands of one reply: one per pass, each with its outcome; the loop
// does not plan the regular sleep while the processor still holds one.
TEST(Assembly, NoRegularSleepWhileCommandsAreLeft)
{
    World w;
    auto a = boot(w, Assembly::fresh());
    a->toGuard();
    const CmdSeq first = a->sm.lastCmdSeq() + 1;
    a->delivery.waiting.push_back({ReplyCommand{first, DecodedCommand::closeIncident(0)},
                                   ReplyCommand{first + 1, DecodedCommand::closeStolen(0)}});
    w.journal.clear();
    const std::optional<SleepPlan> p = a->settle();
    ASSERT_TRUE(p.has_value()) << "Guard sleeps once the commands are done";
    EXPECT_TRUE(w.journal.inOrder({"ack(" + std::to_string(first) + ")", "ack(" + std::to_string(first + 1) + ")"}))
        << w.journal.dump();
    EXPECT_EQ(a->sm.lastCmdSeq(), first + 1);
    EXPECT_TRUE(a->processor.isIdle());
}

// SET_CONFIG and OTA through the loop: their data reach the configuration
// store and the update service under the command's number before the cell,
// and the cell decides by exactly those data -- the same objects, the right
// number.
TEST(Assembly, TheCellReadsTheDataTheProcessorHandedOver)
{
    World w;
    auto a = boot(w, Assembly::fresh());
    a->toGuard();
    w.journal.clear();

    bool configFirst = false;
    a->config.onAccept = [&] { configFirst = !w.journal.has("applyTrial("); };
    const CmdSeq config = a->command(EventType::CmdSetConfig);
    a->settle();
    ASSERT_EQ(a->config.accepted.size(), 1u);
    EXPECT_EQ(a->config.accepted[0].seq, config);
    EXPECT_EQ(a->config.accepted[0].hash, kTestConfigHash);
    EXPECT_TRUE(configFirst) << "the cell asked before the data came";
    EXPECT_TRUE(w.journal.has("ack(" + std::to_string(config) + ")")) << w.journal.dump();

    // Two updates with different limits: the cell reads each command's own.
    a->ota.limitUs = 300 * kSec;
    const CmdSeq first = a->command(EventType::CmdOta);
    a->settle();
    EXPECT_TRUE(w.journal.has("startUpdate(" + std::to_string(first) + ")")) << w.journal.dump();
    ASSERT_FALSE(a->ota.limitLookups.empty());
    EXPECT_EQ(a->ota.limitLookups.back(), first);
    EXPECT_EQ(a->sm.state(), State::Service);

    a->ota.limitUs = 0;   // A setting fault on the server for the second one.
    const CmdSeq second = a->command(EventType::CmdOta);
    a->settle();
    EXPECT_EQ(a->ota.limitLookups.back(), second);
    EXPECT_TRUE(w.journal.has("nack(" + std::to_string(second) + ",InvalidLimit)"))
        << "the cell did not see the second command's limit\n" << w.journal.dump();
    ASSERT_EQ(a->ota.accepted.size(), 2u);
    EXPECT_EQ(a->ota.accepted[1].imagePath, kTestImagePath);
}
