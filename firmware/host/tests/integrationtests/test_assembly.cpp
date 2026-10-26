// Part II, A5b: the real StateMachine inside the real EventLoop (AssemblyRig.h).
//
// The machine's logic is proven by the unit tests; these prove the wiring:
// that events reach the machine through their ports and the round-robin walk,
// that timer notices are born in the timer service and not in a test, that the
// loop's sleep decisions agree with the machine's position, and that "busy"
// and the insurance write work across the seam (A4, A5a).
//
//   1. Start: binding and a reset restore Guard; HELLO, HEARTBEAT a full
//      interval away, and the loop sleeps until it.
//   2. A HEARTBEAT through the whole chain: deep sleep, the RTC table, the
//      timer service's start(), the timer port, the loop, the cell.
//   3. Busy through ActivitySource: the machine has no search, yet a KeySearch
//      operation still open keeps the loop awake; its end lets it sleep.
//   4. The insurance write before sleep, after a failed write in a transition.
//   5. Every cell of the spec's matrix (MatrixSibylla.h) through the loop, and
//      Depleted.

#include "AssemblyRig.h"
#include "MatrixSibylla.h"
#include "core/loop/SleepPolicy.h"
#include <gtest/gtest.h>

#include <atomic>
#include <cctype>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

using namespace ubisum;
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
        a->post(Event::bindingComplete());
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
    a->post(Event::bindingComplete());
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
    EXPECT_EQ(w.nvs.stored->state, State::Guard);
    EXPECT_TRUE(*w.nvs.stored == a->sm.snapshot());

    const std::optional<SleepPlan> again = a->settle();
    ASSERT_TRUE(again.has_value());
    EXPECT_EQ(w.nvs.writes, writes + 1) << "unchanged: flash wears";
}

// --- 5. The matrix through the loop -------------------------------------------

namespace {

void reach(Assembly& a, Col c) {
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
    }
}

// The event of a row arrives the way it would on the board. Returns false if
// it cannot arrive at all: a timer that is not armed in this position never
// fires (in the unit pass the same notice is stale and Ign).
bool arrive(Assembly& a, Ev e) {
    // A key answer with no search running is a late one, with an old number.
    const auto keyAnswer = [&](bool found) {
        if (a.auth.order() != 0)
        {
            if (found)
            {
                a.auth.answerFound();
            }
            else
            {
                a.auth.answerUnverifiable();
            }
        }
        else
        {
            a.post(found ? Event::movementAllowed(0x7fffffffu, KeyKind::Token, 7)
                         : Event::movementUnverifiable(0x7fffffffu));
        }
        return true;
    };
    const auto post = [&](const Event& ev) { a.post(ev); return true; };
    const auto cmd = [&](EventType t) { a.command(t); return true; };
    switch (e) {
        case Ev::BindingComplete:      return post(Event::bindingComplete());
        case Ev::MotionStarted:        return post(Event::motionStarted());
        case Ev::MotionStopped:        return post(Event::motionStopped());
        case Ev::MovementAllowed:      return keyAnswer(true);
        case Ev::MovementUnverifiable: return keyAnswer(false);
        case Ev::TamperA:              return post(Event::tamperA());
        case Ev::TamperB:              return post(Event::tamperB());
        case Ev::BatteryLow:           return post(Event::batteryLow());
        case Ev::BatteryReserve:       return post(Event::batteryReserve());
        case Ev::BatteryRecovered:     return post(Event::batteryRecovered());
        case Ev::OtaFinished:          return post(Event::otaFinished(OtaOutcome::Error));
        case Ev::CheckLimit:           return a.makeDue(TimerType::CheckLimit);
        case Ev::TripRecheck:          return a.makeDue(TimerType::TripRecheck);
        case Ev::Autosleep:            return a.makeDue(TimerType::Autosleep);
        case Ev::ParkingFix:           return a.makeDue(TimerType::ParkingFix);
        case Ev::Heartbeat:            return a.makeDue(TimerType::Heartbeat);
        case Ev::Gnss:                 return a.makeDue(TimerType::Gnss);
        case Ev::IncidentTx:           return a.makeDue(TimerType::IncidentTx);
        case Ev::Still:                return a.makeDue(TimerType::Still);
        case Ev::MovementConfirm:      return a.makeDue(TimerType::MovementConfirm);
        case Ev::OtaTimeout:           return a.makeDue(TimerType::OtaTimeout);
        case Ev::CmdStolen:            return cmd(EventType::CmdStolen);
        case Ev::CmdCloseIncident:     return cmd(EventType::CmdCloseIncident);
        case Ev::CmdSetConfig:         return cmd(EventType::CmdSetConfig);
        case Ev::CmdOta:               return cmd(EventType::CmdOta);
        case Ev::CmdPing:              return cmd(EventType::CmdPing);
        case Ev::ExternalPowerConnected:    return post(Event::externalPowerConnected());
        case Ev::ExternalPowerDisconnected: return post(Event::externalPowerDisconnected());
        case Ev::FaultRecorded:
            a.recordFault(FaultKind::OperationTimeout, static_cast<uint16_t>(OperationKind::GnssFix));
            return true;
        case Ev::FaultReport:          return a.makeDue(TimerType::FaultReport);
    }
    return false;
}

std::string faultsText(const FakeFaultSink& f) {
    std::string s;
    for (const auto& r : f.records)
    {
        s += std::string(faultName(r.kind)) + "(" + std::to_string(r.detail) + ") ";
    }
    return s;
}

// What the loop decided after the cell must agree with the position: a sleep
// only where the policy allows one, and no staying awake for nothing.
void expectSleepAgrees(const Assembly& a, const std::optional<SleepPlan>& plan) {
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

std::string cleanName(std::string s) {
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

// One cell: reach the column through the ports, let the row's event arrive,
// run until nothing is left without time passing.
TEST_P(MatrixLoop, Cell) {
    const Col col = static_cast<Col>(std::get<0>(GetParam()));
    const Row& row = kMatrix[std::get<1>(GetParam())];
    const Cell& cell = row.cells[static_cast<int>(col)];
    SCOPED_TRACE(std::string(colName(col)) + " + " + evName(row.event));

    World w;
    auto a = boot(w, Assembly::fresh());
    reach(*a, col);
    ASSERT_TRUE(isValidPair(a->sm.state(), a->sm.movement()));
    a->expectNothingDueLeft();
    const State s0 = a->sm.state();
    const Movement m0 = a->sm.movement();
    const uint32_t ignored0 = a->count(Counter::IgnoredEvents);
    const int delivered0 = a->crumb.beginCount;
    w.journal.clear();

    const bool arrived = arrive(*a, row.event);
    const std::optional<SleepPlan> plan = a->settle();

    if (!arrived)
    {
        // Not armed here: nothing reaches the machine, nothing changes.
        EXPECT_EQ(cell.kind, Cell::Ign) << "the spec expects a reaction, but the timer is not armed here";
        EXPECT_EQ(a->crumb.beginCount, delivered0);
        EXPECT_EQ(a->count(Counter::IgnoredEvents), ignored0);
        EXPECT_TRUE(w.journal.calls.empty()) << w.journal.dump();
        EXPECT_EQ(a->sm.state(), s0);
        EXPECT_EQ(a->sm.movement(), m0);
    }
    else
    {
        EXPECT_GT(a->crumb.beginCount, delivered0) << "the loop did not deliver the event";
        switch (cell.kind) {
            case Cell::Ign:
                EXPECT_EQ(a->crumb.beginCount, delivered0 + 1);
                EXPECT_EQ(a->count(Counter::IgnoredEvents), ignored0 + 1) << "expected Ign";
                EXPECT_TRUE(w.journal.calls.empty()) << "Ign with side effects:\n" << w.journal.dump();
                EXPECT_EQ(a->sm.state(), s0);
                EXPECT_EQ(a->sm.movement(), m0);
                EXPECT_EQ(a->sm.powerMode(), PowerMode::Normal);
                break;
            case Cell::Same:
                EXPECT_EQ(a->count(Counter::IgnoredEvents), ignored0) << "expected handled";
                EXPECT_EQ(a->sm.state(), s0);
                EXPECT_EQ(a->sm.movement(), m0);
                EXPECT_EQ(a->sm.powerMode(), PowerMode::Normal);
                break;
            case Cell::To:
                EXPECT_EQ(a->count(Counter::IgnoredEvents), ignored0) << "expected handled";
                a->expectPosition(cell.state, cell.movement);
                EXPECT_EQ(a->sm.powerMode(), PowerMode::Normal);
                break;
            case Cell::Depleted:
                EXPECT_EQ(a->sm.state(), s0);
                EXPECT_EQ(a->sm.movement(), m0);
                EXPECT_EQ(a->sm.powerMode(), PowerMode::Depleted);
                break;
        }
    }
    EXPECT_EQ(a->count(Counter::MachineProgramError), 0u);
    EXPECT_TRUE(isValidPair(a->sm.state(), a->sm.movement()));
    EXPECT_TRUE(a->sm.reasons().isValidFor(a->sm.state())) << reasonsText(a->sm.reasons());
    a->expectNothingDueLeft();
    expectSleepAgrees(*a, plan);
    EXPECT_TRUE(a->faults.records.empty()) << faultsText(a->faults);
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

// --- Depleted through the loop ------------------------------------------------

namespace {

class DepletedLoop : public ::testing::TestWithParam<int> {};

std::string colParamName(const ::testing::TestParamInfo<int>& info) {
    return cleanName(colName(static_cast<Col>(info.param)));
}

}  // namespace

// 7.0: after BatteryReserve the loop sleeps; any event but BatteryRecovered
// that arrives is Ign and changes nothing. Depleted cancelled every timer,
// so no timer arrives at all.
TEST_P(DepletedLoop, EverythingIgnored) {
    const Col col = static_cast<Col>(GetParam());
    for (const Row& row : kMatrix)
    {
        if (row.event == Ev::BatteryRecovered)
            continue;
        SCOPED_TRACE(std::string(colName(col)) + " + " + evName(row.event) + " (depleted)");
        World w;
        auto a = boot(w, Assembly::fresh());
        reach(*a, col);
        a->post(Event::batteryReserve());
        const std::optional<SleepPlan> asleep = a->settle();
        ASSERT_EQ(a->sm.powerMode(), PowerMode::Depleted);
        ASSERT_TRUE(asleep.has_value()) << "Depleted sleeps in any position";
        EXPECT_FALSE(a->ts.nextDeadline().has_value()) << "every timer cancelled";
        const State s0 = a->sm.state();
        const Movement m0 = a->sm.movement();
        const MachineSnapshot snap0 = a->sm.snapshot();
        const uint32_t ignored0 = a->count(Counter::IgnoredEvents);
        w.journal.clear();

        const bool arrived = arrive(*a, row.event);
        const std::optional<SleepPlan> plan = a->settle();

        EXPECT_EQ(a->count(Counter::IgnoredEvents), ignored0 + (arrived ? 1u : 0u));
        EXPECT_EQ(a->sm.state(), s0);
        EXPECT_EQ(a->sm.movement(), m0);
        EXPECT_EQ(a->sm.powerMode(), PowerMode::Depleted);
        EXPECT_TRUE(a->sm.snapshot() == snap0);
        EXPECT_TRUE(w.journal.calls.empty()) << w.journal.dump();
        ASSERT_TRUE(plan.has_value());
        EXPECT_EQ(plan->reason(), SleepReason::Regular);
    }
}

// 7.0 + note 17: BatteryRecovered leaves Depleted through the restore table.
TEST_P(DepletedLoop, Recovered) {
    const Col col = static_cast<Col>(GetParam());
    const RecoveredExpect* x = nullptr;
    for (const RecoveredExpect& e : kRecovered)
    {
        if (e.col == col)
        {
            x = &e;
        }
    }
    ASSERT_NE(x, nullptr);

    World w;
    auto a = boot(w, Assembly::fresh());
    reach(*a, col);
    a->post(Event::batteryReserve());
    a->settle();
    a->post(Event::batteryRecovered());
    const std::optional<SleepPlan> plan = a->settle();

    a->expectPosition(x->s, x->m);
    EXPECT_EQ(a->sm.powerMode(), PowerMode::Normal);
    if (x->s == State::Guard)
    {
        EXPECT_TRUE(a->sm.reasons().has(StateReason::Charged));
    }
    a->expectNothingDueLeft();
    expectSleepAgrees(*a, plan);
}

INSTANTIATE_TEST_SUITE_P(Sibylla, DepletedLoop, ::testing::Range(0, kCols), colParamName);
