// Every cell of the state machine's matrix, the machine alone on fakes.
//
// The expectations are the hand copy of the spec's matrix in MatrixSibylla.h,
// shared with the pass through the real event loop (test_assembly.cpp). The
// test brings every event to its cell: a timer is armed and due now, a key
// answer in an incident comes with a search running, a fault report finds
// rows to send. What stops an event before its cell -- a timer not armed or
// not due yet, a key answer with a foreign number -- has tests of its own
// below.

#include "MatrixOutcome.h"
#include "MatrixSibylla.h"
#include "Rig.h"
#include "core/loop/LoopConfig.h"
#include <gtest/gtest.h>

#include <functional>
#include <iterator>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;
using namespace ubisum::sibylla;

namespace {

constexpr AuthOp kForeignOp = 0x7fffffffu;

// The plain way to each pair.
void reachPair(Rig& r, Col c)
{
    switch (c) {
        case Col::Setup:          r.startFresh(); break;
        case Col::Guard:          r.toGuard(); break;
        case Col::CheckMoving:    r.toCheckMoving(); break;
        case Col::CheckStopped:   r.toCheckStopped(); break;
        case Col::TripMoving:     r.toTripMoving(); break;
        case Col::TripStopped:    r.toTripStopped(); break;
        case Col::IncMoving:      r.toIncidentMoving(); break;
        case Col::IncStopped:     r.toIncidentStopped(); break;
        case Col::IncStopped1Min: r.toIncidentStopped1Min(); break;
        case Col::Service:        r.toService(); break;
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

// A timer of the machine, armed and due now: consume() takes it, the cell runs.
void dueNow(Rig& r, TimerType t)
{
    r.timers.table[timerIndex(t)] = FakeTimers::Entry{true, r.clock.now};
}

// In an incident the key is searched for only when the bike moves off: stop,
// move off, and come back to the column with the search running.
void toIncidentWithSearch(Rig& r, Col c)
{
    r.toIncidentStopped();
    r.motionStarted();
    if (c == Col::IncMoving)
        return;
    r.motionStopped();
    if (c == Col::IncStopped)
        return;
    dueNow(r, TimerType::Still);
    r.handle(Event::createTimer(TimerType::Still));
}

// Incident/Moving with a movement not long enough yet: the only position in
// which MovementConfirm has something to confirm.
void toIncidentMovingUnconfirmed(Rig& r)
{
    r.toGuard();
    r.motionStarted();
    r.handle(Event::createTamperA());
}

// The column, reached so that the event can act in it.
void reach(Rig& r, Col c, Ev e)
{
    if (isIncident(c) && needsSearch(e))
    {
        toIncidentWithSearch(r, c);
    }
    else if (c == Col::IncMoving && e == Ev::MovementConfirm)
    {
        toIncidentMovingUnconfirmed(r);
    }
    else
    {
        reachPair(r, c);
    }
}

// What the event needs before it arrives, apart from the position.
void prepare(Rig& r, Ev e)
{
    if (e == Ev::FaultReport)
    {
        r.faults.outstanding = true;   // Rows to send.
    }
}

// The event of a row. A key answer goes to the running search, if there is
// one; otherwise it is a late answer with an old number.
Event eventOf(Rig& r, Ev e)
{
    if (const std::optional<TimerType> t = timerOf(e))
    {
        dueNow(r, *t);
        return Event::createTimer(*t);
    }
    const AuthOp op = r.sm.fields().authOp != 0 ? r.sm.fields().authOp : kForeignOp;
    const CmdSeq seq = r.sm.lastCmdSeq() + 1;
    switch (e) {
        case Ev::BindingComplete:           return Event::createBindingComplete();
        case Ev::MotionStarted:             return Event::createMotionStarted();
        case Ev::MotionStopped:             return Event::createMotionStopped();
        case Ev::MovementAllowed:           return Event::createMovementAllowed(op, KeyKind::Token, 7);
        case Ev::MovementUnverifiable:      return Event::createMovementUnverifiable(op);
        case Ev::TamperA:                   return Event::createTamperA();
        case Ev::TamperB:                   return Event::createTamperB();
        case Ev::BatteryReserve:            return Event::createBatteryReserve();
        case Ev::BatteryRecovered:          return Event::createBatteryRecovered();
        case Ev::OtaFinished:               return Event::createOtaFinished(OtaOutcome::Error);
        case Ev::CmdStolen:                 return Event::createCommand(EventType::CmdStolen, seq);
        case Ev::CmdCloseIncident:          return Event::createCloseIncident(seq, r.sm.fields().incidentId);
        case Ev::CmdSetConfig:              return Event::createCommand(EventType::CmdSetConfig, seq);
        case Ev::CmdOta:                    return Event::createCommand(EventType::CmdOta, seq);
        case Ev::ExternalPowerConnected:    return Event::createExternalPowerConnected();
        case Ev::ExternalPowerDisconnected: return Event::createExternalPowerDisconnected();
        case Ev::FaultRecorded:             return Event::createFaultRecorded();
        case Ev::CmdCloseStolen:            return Event::createCloseStolen(seq, r.sm.fields().incidentId);
        case Ev::CmdRefused:
            return Event::createRefused(seq, CommandRefusal{NackReason::InvalidCommand, InvalidReason::FieldMissing, 2});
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
        case Ev::FaultReport:               break;   // Timers: above.
    }
    ADD_FAILURE() << "no event for " << evName(e);
    return Event::createBindingComplete();
}

Trace traceOf(const Rig& r)
{
    Trace t;
    t.state = r.sm.state();
    t.movement = r.sm.movement();
    t.power = r.sm.powerMode();
    t.charged = r.sm.reasons().has(StateReason::Charged);
    t.ignored = r.count(Counter::IgnoredEvents);
    t.violations = static_cast<uint32_t>(r.faultSink.countContract(ContractViolationKind::CommandInDepleted));
    t.commandsInDepleted = r.count(Counter::CommandsInDepleted);
    t.lastCmdSeq = r.sm.lastCmdSeq();
    t.stateEnteredUs = r.sm.fields().stateEnteredUs;
    return t;
}

std::optional<uint64_t> deadlineOf(const Rig& r, TimerType t)
{
    if (!r.timers.armed(t))
        return std::nullopt;
    return r.timers.deadline(t);
}

After afterOf(const Rig& r)
{
    After a;
    a.trace = traceOf(r);
    a.journal = &r.journal;
    a.nowUs = r.clock.now;
    a.heartbeatDeadlineUs = deadlineOf(r, TimerType::Heartbeat);
    a.faultReportDeadlineUs = deadlineOf(r, TimerType::FaultReport);
    return a;
}

// The cell's outcome, or one of its two.
void expectCell(const Cell& cell, Ev e, Col frozenIn, const Trace& before, const After& after)
{
    const std::string first = mismatch(cell.first, e, frozenIn, before, after);
    if (!cell.isTwoWay())
    {
        EXPECT_TRUE(first.empty()) << first;
        return;
    }
    const std::string second = mismatch(cell.second, e, frozenIn, before, after);
    EXPECT_TRUE(first.empty() || second.empty()) << "neither outcome: " << first << "| " << second;
}

void expectSound(const Rig& r)
{
    EXPECT_EQ(r.faultSink.count(FaultKind::StateMachineError), 0);
    EXPECT_TRUE(isValidPair(r.sm.state(), r.sm.movement()));
    EXPECT_TRUE(r.sm.reasons().isValidFor(r.sm.state())) << reasonsText(r.sm.reasons());
}

std::string where(Col c, Ev e)
{
    return std::string(colName(c)) + " + " + evName(e);
}

// One cell: the column reached, the event at its cell, the outcome checked.
// `frozenIn` is the pair a Depleted column freezes.
void runCell(const Row& row, Col col, Col frozenIn)
{
    Rig r;
    reach(r, col == Col::Depleted ? frozenIn : col, row.event);
    if (col == Col::Depleted)
    {
        r.handle(Event::createBatteryReserve());
        ASSERT_EQ(r.sm.powerMode(), PowerMode::Depleted);
    }
    prepare(r, row.event);
    const Trace before = traceOf(r);
    const Event e = eventOf(r, row.event);
    r.journal.clear();

    r.handle(e);

    const Cell& cell = row.cells[static_cast<int>(col)];
    expectCell(cell, row.event, frozenIn, before, afterOf(r));
    if (cell.first.kind == Outcome::Violation)
    {
        EXPECT_EQ(r.count(Counter::IgnoredEvents), before.ignored) << "a violation is not an Ign cell";
    }
    expectSound(r);
}

} // namespace

TEST(Matrix, EveryEventIsOneRow)
{
    ASSERT_EQ(std::size(kMatrix), static_cast<size_t>(kEvCount));
    for (int i = 0; i < kEvCount; ++i)
    {
        int rows = 0;
        for (const Row& row : kMatrix)
        {
            if (row.event == static_cast<Ev>(i))
            {
                ++rows;
            }
        }
        EXPECT_EQ(rows, 1) << evName(static_cast<Ev>(i));
    }
}

TEST(Matrix, EveryCell)
{
    for (const Row& row : kMatrix)
    {
        for (int i = 0; i < kPairCols; ++i)
        {
            const Col col = static_cast<Col>(i);
            SCOPED_TRACE(where(col, row.event));
            runCell(row, col, col);
        }
        for (int i = 0; i < kPairCols; ++i)
        {
            const Col frozenIn = static_cast<Col>(i);
            SCOPED_TRACE(where(Col::Depleted, row.event) + ", frozen in " + colName(frozenIn));
            runCell(row, Col::Depleted, frozenIn);
        }
    }
}

// A timer notice whose entry consume() does not release -- not armed, or
// armed for later -- stops before the cell, in every column: Ign, no call,
// and a later deadline stays where it was.
TEST(Matrix, TimerNotDueIsIgnoredBeforeTheCell)
{
    for (size_t t = 0; t < kTimerTypeCount; ++t)
    {
        const auto type = static_cast<TimerType>(t);
        for (int i = 0; i < kCols; ++i)
        {
            for (const bool later : {false, true})
            {
                const Col col = static_cast<Col>(i);
                SCOPED_TRACE(std::string(colName(col)) + " + " + timerName(type) +
                             (later ? ", armed for later" : ", not armed"));
                Rig r;
                if (col == Col::Depleted)
                {
                    r.toGuard();
                    r.handle(Event::createBatteryReserve());
                }
                else
                {
                    reachPair(r, col);
                }
                const uint64_t deadline = r.clock.now + 3600 * 1'000'000ULL;
                r.timers.table[t] = later ? FakeTimers::Entry{true, deadline} : FakeTimers::Entry{};
                const Trace before = traceOf(r);
                r.journal.clear();

                r.handle(Event::createTimer(type));

                EXPECT_TRUE(mismatch(Ign, rowOf(type), col, before, afterOf(r)).empty())
                    << mismatch(Ign, rowOf(type), col, before, afterOf(r));
                EXPECT_EQ(r.timers.armed(type), later);
                if (later)
                {
                    EXPECT_EQ(r.timers.deadline(type), deadline);
                }
            }
        }
    }
}

// A key answer with a number other than the running search's stops before
// the cell: Ign, no call -- also where a search runs.
TEST(Matrix, ForeignKeyAnswerIsIgnoredBeforeTheCell)
{
    for (int i = 0; i < kPairCols; ++i)
    {
        for (const bool found : {true, false})
        {
            const Col col = static_cast<Col>(i);
            SCOPED_TRACE(std::string(colName(col)) + (found ? " + MovementAllowed" : " + MovementUnverifiable"));
            Rig r;
            reach(r, col, Ev::MovementAllowed);
            const AuthOp op = r.sm.fields().authOp + 1;
            const Trace before = traceOf(r);
            r.journal.clear();

            r.handle(found ? Event::createMovementAllowed(op, KeyKind::Token, 7)
                           : Event::createMovementUnverifiable(op));

            const std::string m = mismatch(Ign, Ev::MovementAllowed, col, before, afterOf(r));
            EXPECT_TRUE(m.empty()) << m;
        }
    }
}

// The two-way cells, each way. Which way a cell goes depends on what it reads;
// the pass above takes one way per cell, these take each.
namespace {

struct Branch {
    const char* name;
    Col         col;
    Ev          event;
    bool        second;                    // Which outcome of the cell.
    std::function<void(Rig&)> reach;
    std::function<void(Rig&)> act;
};

void fireDue(Rig& r, TimerType t)
{
    dueNow(r, t);
    r.handle(Event::createTimer(t));
}

const Branch kBranches[] = {
    {"StoppedCheckEndsInAnIncident", Col::CheckStopped, Ev::CheckLimit, false,
     [](Rig& r) { r.toCheckStopped(); },
     [](Rig& r) { fireDue(r, TimerType::CheckLimit); }},
    {"StoppedCheckWasAShortMovement", Col::CheckStopped, Ev::CheckLimit, true,
     [](Rig& r) { r.toCheckMoving(); r.advance(8); r.motionStopped(); },
     [](Rig& r) { fireDue(r, TimerType::CheckLimit); }},
    {"UnverifiableStoppedCheckEndsInAnIncident", Col::CheckStopped, Ev::MovementUnverifiable, false,
     [](Rig& r) { r.toCheckStopped(); },
     [](Rig& r) { r.unverifiable(); }},
    {"UnverifiableStoppedCheckWasAShortMovement", Col::CheckStopped, Ev::MovementUnverifiable, true,
     [](Rig& r) { r.toCheckMoving(); r.advance(8); r.motionStopped(); },
     [](Rig& r) { r.unverifiable(); }},
    {"IncidentStops", Col::IncMoving, Ev::MotionStopped, false,
     [](Rig& r) { r.toIncidentMoving(); },
     [](Rig& r) { r.motionStopped(); }},
    {"IncidentWasAShortMovement", Col::IncMoving, Ev::MotionStopped, true,
     [](Rig& r) { r.toCheckMoving(); r.unverifiable(); r.advance(5); },
     [](Rig& r) { r.motionStopped(); }},
    {"UpdateSucceedsAndReboots", Col::Service, Ev::OtaFinished, false,
     [](Rig& r) { r.toService(); },
     [](Rig& r) { r.handle(Event::createOtaFinished(OtaOutcome::Success)); }},
    {"UpdateFails", Col::Service, Ev::OtaFinished, true,
     [](Rig& r) { r.toService(); },
     [](Rig& r) { r.handle(Event::createOtaFinished(OtaOutcome::Error)); }},
    {"UpdateStarts", Col::Guard, Ev::CmdOta, false,
     [](Rig& r) { r.toGuard(); },
     [](Rig& r) { r.command(EventType::CmdOta); }},
    {"UpdateRefusedOnALowBattery", Col::Guard, Ev::CmdOta, true,
     [](Rig& r) { r.toGuard(); r.power.updateAllowed = false; },
     [](Rig& r) { r.command(EventType::CmdOta); }},
    {"UpdateRefusedForTooLongALimit", Col::Guard, Ev::CmdOta, true,
     [](Rig& r) { r.toGuard(); r.ota.limitUs = kMaxAwakeServiceUs; },
     [](Rig& r) { r.command(EventType::CmdOta); }},
};

const Row& rowOf(Ev e)
{
    for (const Row& row : kMatrix)
    {
        if (row.event == e)
            return row;
    }
    ADD_FAILURE() << "no row " << evName(e);
    return kMatrix[0];
}

} // namespace

TEST(Matrix, EveryTwoWayCellBothWays)
{
    for (const Row& row : kMatrix)
    {
        for (int i = 0; i < kCols; ++i)
        {
            if (!row.cells[i].isTwoWay())
                continue;
            for (const bool second : {false, true})
            {
                bool covered = false;
                for (const Branch& b : kBranches)
                {
                    if (b.col == static_cast<Col>(i) && b.event == row.event && b.second == second)
                    {
                        covered = true;
                    }
                }
                EXPECT_TRUE(covered) << where(static_cast<Col>(i), row.event)
                                     << (second ? ": second" : ": first") << " way not driven";
            }
        }
    }

    for (const Branch& b : kBranches)
    {
        SCOPED_TRACE(b.name);
        Rig r;
        b.reach(r);
        const Trace before = traceOf(r);
        r.journal.clear();

        b.act(r);

        const Cell& cell = rowOf(b.event).cells[static_cast<int>(b.col)];
        ASSERT_TRUE(cell.isTwoWay());
        const std::string m = mismatch(b.second ? cell.second : cell.first, b.event, b.col, before, afterOf(r));
        EXPECT_TRUE(m.empty()) << m;
        expectSound(r);
    }
}

// For the cells that matter to the owner, the calls that must happen, in
// order (other calls may be in between); and for "=" cells, the calls that
// show the cell itself ran. Copied by hand from the spec's notes and its
// order of actions in a transition.
namespace {

struct KeyActions {
    Col col;
    Ev  event;
    std::vector<std::string> calls;
};

const KeyActions kKeyActions[] = {
    // Into Incident: the numbers, then the snapshot before the radio, START,
    // session last.
    {Col::Guard,        Ev::TamperA,      {"takeSeq()", "persist(Incident/Stopped {TamperA}", "enqueue(IncidentStart",
                                           "enqueue(Tamper", "requestSession()"}},
    {Col::Service,      Ev::TamperA,      {"abortUpdate()", "persist(Incident/Stopped", "enqueue(IncidentStart",
                                           "enqueue(Tamper", "requestSession()"}},
    {Col::CheckMoving,  Ev::CheckLimit,   {"cancelCheck(", "persist(Incident/Moving {NoKey}", "enqueue(IncidentStart",
                                           "arm(Gnss", "requestSession()"}},
    {Col::CheckStopped, Ev::CheckLimit,   {"persist(Incident/Stopped {NoKey}", "enqueue(IncidentStart",
                                           "arm(IncidentTx,0s)", "requestSession()"}},
    {Col::Guard,        Ev::CmdStolen,    {"persist(Incident/Stopped {Stolen}", "enqueue(IncidentStart", "ack(",
                                           "requestSession()"}},
    {Col::TripMoving,   Ev::CmdStolen,    {"persist(Incident/Moving {Stolen}", "enqueue(IncidentStart", "ack(",
                                           "requestSession()"}},
    // A second tamper loop in an incident: its own message and a session.
    {Col::IncStopped,   Ev::TamperB,      {"enqueue(Tamper", "requestSession()"}},
    // Into Check: a key search with its limit.
    {Col::Guard,        Ev::MotionStarted, {"persist(Check/Moving {Motion}", "sensor(WaitStop,Ride)",
                                            "arm(CheckLimit,30s)", "requestCheck("}},
    {Col::TripMoving,   Ev::TripRecheck,  {"persist(Check/Moving {TripRecheck}", "arm(CheckLimit", "requestCheck("}},
    // Out of Check: no radio in Trip.
    {Col::CheckMoving,  Ev::MovementAllowed, {"cancelCheck(", "persist(Trip/Moving {Token}", "arm(TripRecheck"}},
    // The key closes an incident: CLOSED goes out at once, even from Trip.
    {Col::IncMoving,    Ev::MovementAllowed, {"cancelCheck(", "persist(Trip/Moving {Token}",
                                              "enqueue(IncidentClosed", "requestSession()"}},
    // The search in an incident gives up; the incident goes on.
    {Col::IncMoving,      Ev::CheckLimit,           {"cancelCheck("}},
    {Col::IncStopped,     Ev::CheckLimit,           {"cancelCheck("}},
    {Col::IncStopped1Min, Ev::CheckLimit,           {"cancelCheck("}},
    {Col::IncMoving,      Ev::MovementUnverifiable, {"cancelCheck("}},
    {Col::IncStopped,     Ev::MovementUnverifiable, {"cancelCheck("}},
    {Col::IncStopped1Min, Ev::MovementUnverifiable, {"cancelCheck("}},
    // Closing an incident by the owner: snapshot with the command, CLOSED, ACK, session.
    {Col::IncStopped,   Ev::CmdCloseIncident, {"persist(Guard/Stopped {ClosedByOwner}", "enqueue(IncidentClosed",
                                               "ack(", "requestSession()"}},
    {Col::IncMoving,    Ev::CmdCloseIncident, {"persist(Check/Moving {ClosedByOwner}", "enqueue(IncidentClosed",
                                               "ack(", "requestCheck(", "requestSession()"}},
    // The parking point; a track point on the move.
    {Col::Guard,        Ev::ParkingFix,   {"captureParkingPoint()"}},
    {Col::IncMoving,    Ev::Gnss,         {"arm(Gnss", "requestTrackPoint()"}},
    // The ladder: one point at the stop, then the session.
    {Col::IncStopped,   Ev::IncidentTx,   {"arm(IncidentTx,60s)", "requestTrackPoint()", "requestSession()"}},
    // An update.
    {Col::Guard,        Ev::CmdOta,       {"persist(Service/Stopped {OtaCommand}", "ack(", "arm(OtaTimeout",
                                           "startUpdate("}},
    {Col::Service,      Ev::OtaTimeout,   {"abortUpdate()", "persist(Guard/Stopped {OtaFailed}",
                                           "enqueue(OtaReport)", "requestSession()"}},
    // The freeze.
    {Col::IncStopped1Min, Ev::BatteryReserve, {"cancelAll()", "persist(Incident/Stopped1Min Depleted",
                                               "enqueue(BatteryDead", "sensor(Off", "requestSession()"}},
};

} // namespace

// The oracle itself: a wrong outcome must not pass. Each case spoils one thing
// a command cell must do -- the trace of a real event, then one detail
// changed -- and the oracle must name it.
namespace {

struct Command {
    Rig    r;
    Trace  before;
    After  after;
    CmdSeq seq = 0;
};

void runCommand(Command& c, Col col, EventType type)
{
    reachPair(c.r, col);
    c.before = traceOf(c.r);
    c.r.journal.clear();
    c.seq = c.r.command(type);
    c.after = afterOf(c.r);
}

// The journal of the event with every call that starts with `from` replaced
// by `to`, or removed if `to` is empty.
CallJournal changed(const CallJournal& j, const std::string& from, const std::string& to)
{
    CallJournal out;
    for (const std::string& call : j.calls)
    {
        if (call.rfind(from, 0) != 0)
        {
            out.calls.push_back(call);
        }
        else if (!to.empty())
        {
            out.calls.push_back(to);
        }
    }
    return out;
}

} // namespace

TEST(MatrixOutcome, RejectsAWrongOutcome)
{
    Command close;
    runCommand(close, Col::Guard, EventType::CmdCloseIncident);
    const std::string n = std::to_string(close.seq);
    ASSERT_EQ(mismatch(Ack, Ev::CmdCloseIncident, Col::Guard, close.before, close.after), "") << "the real outcome";

    const auto rejected = [&](const After& a, const char* what) {
        EXPECT_NE(mismatch(Ack, Ev::CmdCloseIncident, Col::Guard, close.before, a), "") << what;
    };
    After a = close.after;
    a.trace.lastCmdSeq = close.before.lastCmdSeq;
    rejected(a, "not accepted");

    const CallJournal noSnapshot = changed(*close.after.journal, "persist(", "");
    a = close.after;
    a.journal = &noSnapshot;
    rejected(a, "no snapshot with the command's number");

    const CallJournal noReply = changed(*close.after.journal, "ack(", "");
    a = close.after;
    a.journal = &noReply;
    rejected(a, "no reply");

    const CallJournal otherNumber = changed(*close.after.journal, "ack(", "ack(" + std::to_string(close.seq + 1) + ")");
    a = close.after;
    a.journal = &otherNumber;
    rejected(a, "a reply to another number");

    CallJournal twoReplies = *close.after.journal;
    twoReplies.calls.push_back("ack(" + n + ")");
    a = close.after;
    a.journal = &twoReplies;
    rejected(a, "two replies");

    const CallJournal nackInstead = changed(*close.after.journal, "ack(", "nack(" + n + ",Busy)");
    a = close.after;
    a.journal = &nackInstead;
    rejected(a, "NACK where the cell says ACK");

    Command ota;
    runCommand(ota, Col::TripMoving, EventType::CmdOta);
    ASSERT_EQ(mismatch(NackBusy, Ev::CmdOta, Col::TripMoving, ota.before, ota.after), "") << "the real outcome";
    const CallJournal otherReason =
        changed(*ota.after.journal, "nack(", "nack(" + std::to_string(ota.seq) + ",InvalidConfig)");
    a = ota.after;
    a.journal = &otherReason;
    EXPECT_NE(mismatch(NackBusy, Ev::CmdOta, Col::TripMoving, ota.before, a), "") << "another reason";

    Command setup;
    runCommand(setup, Col::Setup, EventType::CmdCloseIncident);
    ASSERT_EQ(mismatch(Ign, Ev::CmdCloseIncident, Col::Setup, setup.before, setup.after), "") << "the real outcome";
    a = setup.after;
    a.trace.lastCmdSeq = setup.before.lastCmdSeq + 1;
    EXPECT_NE(mismatch(Ign, Ev::CmdCloseIncident, Col::Setup, setup.before, a), "") << "accepted while ignored";
}

TEST(Matrix, KeyActionsOfCells)
{
    for (const KeyActions& k : kKeyActions)
    {
        SCOPED_TRACE(where(k.col, k.event));
        Rig r;
        reach(r, k.col, k.event);
        prepare(r, k.event);
        const Event e = eventOf(r, k.event);
        r.journal.clear();
        r.handle(e);
        EXPECT_TRUE(r.journal.inOrder(k.calls)) << r.journal.dump();
    }
}

// What a "=" cell changes in the machine's own fields, where no call shows it.
TEST(Matrix, SearchInAnIncidentGivesUp)
{
    for (const Col col : {Col::IncMoving, Col::IncStopped, Col::IncStopped1Min})
    {
        for (const Ev ev : {Ev::CheckLimit, Ev::MovementUnverifiable})
        {
            SCOPED_TRACE(where(col, ev));
            Rig r;
            reach(r, col, ev);
            ASSERT_NE(r.sm.fields().authOp, 0u);
            const uint32_t stopped = r.count(Counter::KeySearchStopped);
            r.handle(eventOf(r, ev));
            EXPECT_EQ(r.count(Counter::KeySearchStopped), stopped + 1);
            EXPECT_EQ(r.sm.fields().authOp, 0u);
        }
    }
}

TEST(Matrix, MovementConfirmConfirms)
{
    Rig r;
    reach(r, Col::IncMoving, Ev::MovementConfirm);
    ASSERT_FALSE(r.sm.fields().movementConfirmed);
    r.handle(eventOf(r, Ev::MovementConfirm));
    EXPECT_TRUE(r.sm.fields().movementConfirmed);
}

// The matrix runs OTA with a sane limit. A bad one is named as InvalidLimit
// in every column where the command reaches a cell: Guard and the rest alike.
TEST(Matrix, OtaWithABadLimitIsInvalidEverywhere)
{
    for (int i = static_cast<int>(Col::Guard); i < kPairCols; ++i)
    {
        for (const uint64_t limitUs : {uint64_t{0}, kMaxAwakeServiceUs})
        {
            Rig r;
            reachPair(r, static_cast<Col>(i));
            SCOPED_TRACE(std::string(colName(static_cast<Col>(i))) + ", limit " + std::to_string(limitUs));
            const State state = r.sm.state();
            r.ota.limitUs = limitUs;
            r.journal.clear();
            const CmdSeq seq = r.command(EventType::CmdOta);
            EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",InvalidLimit)")) << r.journal.dump();
            EXPECT_EQ(r.sm.state(), state);
            EXPECT_EQ(r.sm.lastCmdSeq(), seq);
        }
    }
}

TEST(Matrix, AllowedPairsReachable)
{
    for (int i = 0; i < kPairCols; ++i)
    {
        Rig r;
        reachPair(r, static_cast<Col>(i));
        SCOPED_TRACE(colName(static_cast<Col>(i)));
        EXPECT_TRUE(isValidPair(r.sm.state(), r.sm.movement()));
        EXPECT_EQ(r.faultSink.count(FaultKind::StateMachineError), 0);
    }
}
