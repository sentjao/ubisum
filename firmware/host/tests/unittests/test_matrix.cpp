// Spec 5.2, section 12, test 1: every cell of the matrices 7.0-7.3.
//
// The expectations are the hand copy of the spec's matrix in MatrixSibylla.h,
// shared with the pass through the real event loop (test_assembly.cpp).
//
// Events that carry a number (timers, key search results) are sent with the
// current number when one exists. A timer that cannot be armed in the
// column's starting position is therefore stale and ignored - "Ign" in the
// table either way. The non-Ign cells of such events have their own tests in
// test_rules.cpp (ParkingFix, MovementConfirm, key search in an incident).

#include "MatrixSibylla.h"
#include "Rig.h"
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::sibylla;

namespace {

void reach(Rig& r, Col c) {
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
    }
}

Event timerEvent(Rig& r, TimerType t) {
    // If armed, at its deadline; otherwise the notice is stale and consume()
    // refuses it.
    if (r.timers.armed(t) && r.timers.deadline(t) > r.clock.now)
    {
        r.clock.now = r.timers.deadline(t);
    }
    return Event::timer(t);
}

Event makeEvent(Rig& r, Ev e) {
    const AuthOp op = r.sm.fields().authOp != 0 ? r.sm.fields().authOp : 0x7fffffffu;
    const CmdSeq seq = r.sm.lastCmdSeq() + 1;
    switch (e) {
        case Ev::BindingComplete:      return Event::bindingComplete();
        case Ev::MotionStarted:        return Event::motionStarted();
        case Ev::MotionStopped:        return Event::motionStopped();
        case Ev::MovementAllowed:      return Event::movementAllowed(op, KeyKind::Token, 7);
        case Ev::MovementUnverifiable: return Event::movementUnverifiable(op);
        case Ev::TamperA:              return Event::tamperA();
        case Ev::TamperB:              return Event::tamperB();
        case Ev::BatteryLow:           return Event::batteryLow();
        case Ev::BatteryReserve:       return Event::batteryReserve();
        case Ev::BatteryRecovered:     return Event::batteryRecovered();
        case Ev::OtaFinished:          return Event::otaFinished(OtaOutcome::Error);
        case Ev::CheckLimit:           return timerEvent(r, TimerType::CheckLimit);
        case Ev::TripRecheck:          return timerEvent(r, TimerType::TripRecheck);
        case Ev::Autosleep:            return timerEvent(r, TimerType::Autosleep);
        case Ev::ParkingFix:           return timerEvent(r, TimerType::ParkingFix);
        case Ev::Heartbeat:            return timerEvent(r, TimerType::Heartbeat);
        case Ev::Gnss:                 return timerEvent(r, TimerType::Gnss);
        case Ev::IncidentTx:           return timerEvent(r, TimerType::IncidentTx);
        case Ev::Still:                return timerEvent(r, TimerType::Still);
        case Ev::MovementConfirm:      return timerEvent(r, TimerType::MovementConfirm);
        case Ev::OtaTimeout:           return timerEvent(r, TimerType::OtaTimeout);
        case Ev::CmdStolen:            return Event::command(EventType::CmdStolen, seq);
        case Ev::CmdCloseIncident:     return Event::command(EventType::CmdCloseIncident, seq);
        case Ev::CmdSetConfig:         return Event::command(EventType::CmdSetConfig, seq);
        case Ev::CmdOta:               return Event::command(EventType::CmdOta, seq);
        case Ev::CmdPing:              return Event::command(EventType::CmdPing, seq);
        case Ev::ExternalPowerConnected:    return Event::externalPowerConnected();
        case Ev::ExternalPowerDisconnected: return Event::externalPowerDisconnected();
        case Ev::FaultRecorded:        return Event::faultRecorded();
        case Ev::FaultReport:          return timerEvent(r, TimerType::FaultReport);
    }
    return Event::bindingComplete();
}

std::string where(Col c, Ev e) { return std::string(colName(c)) + " + " + evName(e); }

} // namespace

TEST(Matrix, NormalModeEveryCell) {
    // Every event of the table appears once.
    ASSERT_EQ(std::size(kMatrix), 30u);

    for (const Row& row : kMatrix) {
        for (int i = 0; i < kCols; ++i) {
            const Col col = static_cast<Col>(i);
            const Cell& cell = row.cells[i];
            Rig r;
            reach(r, col);
            const State s0 = r.sm.state();
            const Movement m0 = r.sm.movement();
            const uint32_t ignored0 = r.count(Counter::IgnoredEvents);
            const Event e = makeEvent(r, row.event);
            r.journal.clear();

            r.handle(e);

            SCOPED_TRACE(where(col, row.event));
            switch (cell.kind) {
                case Cell::Ign:
                    // Ign: counter and log, nothing else (finding N4).
                    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0 + 1) << "expected Ign";
                    EXPECT_TRUE(r.journal.calls.empty()) << "Ign with side effects:\n" << r.journal.dump();
                    EXPECT_EQ(r.sm.state(), s0);
                    EXPECT_EQ(r.sm.movement(), m0);
                    EXPECT_EQ(r.sm.powerMode(), PowerMode::Normal);
                    break;
                case Cell::Same:
                    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0) << "expected handled";
                    EXPECT_EQ(r.sm.state(), s0);
                    EXPECT_EQ(r.sm.movement(), m0);
                    EXPECT_EQ(r.sm.powerMode(), PowerMode::Normal);
                    break;
                case Cell::To:
                    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0) << "expected handled";
                    r.expectPosition(cell.state, cell.movement);
                    EXPECT_EQ(r.sm.powerMode(), PowerMode::Normal);
                    break;
                case Cell::Depleted:
                    EXPECT_EQ(r.sm.state(), s0);
                    EXPECT_EQ(r.sm.movement(), m0);
                    EXPECT_EQ(r.sm.powerMode(), PowerMode::Depleted);
                    break;
            }
            EXPECT_EQ(r.count(Counter::MachineProgramError), 0u);
            EXPECT_TRUE(isValidPair(r.sm.state(), r.sm.movement()));
            EXPECT_TRUE(r.sm.reasons().isValidFor(r.sm.state())) << reasonsText(r.sm.reasons());
        }
    }
}

// Spec 5.2, section 12, test 1, column "key actions" (finding N5): for the
// transitions that matter to the owner, the calls that must happen, in
// order (other calls may be in between). Copied by hand from the notes of
// section 7.4 and the order of section 9.4.
namespace {

struct KeyActions {
    Col col;
    Ev  event;
    std::vector<std::string> calls;
};

const KeyActions kKeyActions[] = {
    // Into Incident: snapshot before the radio, START, session last.
    {Col::Guard,        Ev::TamperA,      {"persist(Incident/Stopped {TamperA} #1", "enqueue(IncidentStart #1)",
                                           "enqueue(Tamper #1)", "requestSession()"}},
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
    // Into Check: a key search with its limit.
    {Col::Guard,        Ev::MotionStarted, {"persist(Check/Moving {Motion}", "sensor(WaitStop,Ride)",
                                            "arm(CheckLimit,30s)", "requestCheck("}},
    {Col::TripMoving,   Ev::TripRecheck,  {"persist(Check/Moving {TripRecheck}", "arm(CheckLimit", "requestCheck("}},
    // Out of Check: no radio in Trip.
    {Col::CheckMoving,  Ev::MovementAllowed, {"cancelCheck(", "persist(Trip/Moving {Token}", "arm(TripRecheck"}},
    // Closing an incident by the owner: snapshot with the command, CLOSED, ACK, session.
    {Col::IncStopped,   Ev::CmdCloseIncident, {"persist(Guard/Stopped {ClosedByOwner}", "enqueue(IncidentClosed",
                                               "ack(", "requestSession()"}},
    {Col::IncMoving,    Ev::CmdCloseIncident, {"persist(Check/Moving {ClosedByOwner}", "enqueue(IncidentClosed",
                                               "ack(", "requestCheck(", "requestSession()"}},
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

TEST(Matrix, KeyActionsOfTransitions) {
    for (const KeyActions& k : kKeyActions) {
        Rig r;
        reach(r, k.col);
        const Event e = makeEvent(r, k.event);
        r.journal.clear();
        r.handle(e);
        SCOPED_TRACE(where(k.col, k.event));
        EXPECT_TRUE(r.journal.inOrder(k.calls)) << r.journal.dump();
    }
}

// 7.0: in Depleted every event but BatteryRecovered is Ign and changes
// nothing at all: no call of any service.
TEST(Matrix, DepletedEverythingIgnored) {
    for (int i = 0; i < kCols; ++i) {
        const Col col = static_cast<Col>(i);
        for (const Row& row : kMatrix) {
            if (row.event == Ev::BatteryRecovered) continue;
            Rig r;
            reach(r, col);
            r.handle(Event::batteryReserve());
            const State s0 = r.sm.state();
            const Movement m0 = r.sm.movement();
            const MachineSnapshot snap0 = r.sm.snapshot();
            const uint32_t ignored0 = r.count(Counter::IgnoredEvents);
            r.journal.clear();

            r.handle(makeEvent(r, row.event));

            SCOPED_TRACE(where(col, row.event) + " (depleted)");
            EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0 + 1);  // Counted once, like any Ign.
            EXPECT_EQ(r.sm.state(), s0);
            EXPECT_EQ(r.sm.movement(), m0);
            EXPECT_EQ(r.sm.powerMode(), PowerMode::Depleted);
            EXPECT_TRUE(r.sm.snapshot() == snap0);
            EXPECT_TRUE(r.journal.calls.empty()) << r.journal.dump();
        }
    }
}

// 7.0 + note 17: BatteryRecovered leaves Depleted through the restore table.
TEST(Matrix, DepletedRecovered) {
    for (const RecoveredExpect& x : kRecovered)
    {
        Rig r;
        reach(r, x.col);
        r.handle(Event::batteryReserve());
        r.handle(Event::batteryRecovered());
        SCOPED_TRACE(colName(x.col));
        r.expectPosition(x.s, x.m);
        EXPECT_EQ(r.sm.powerMode(), PowerMode::Normal);
        if (x.s == State::Guard) {
            EXPECT_TRUE(r.sm.reasons().has(StateReason::Charged));
        }
    }
}

// Spec 5.2, section 12, test 2: handler choice. In Depleted any pair goes to
// the one Depleted handler; the invalid pairs never appear (checked above
// and by the random-sequence test).
TEST(Matrix, AllowedPairsReachable) {
    for (int i = 0; i < kCols; ++i) {
        Rig r;
        reach(r, static_cast<Col>(i));
        SCOPED_TRACE(colName(static_cast<Col>(i)));
        EXPECT_TRUE(isValidPair(r.sm.state(), r.sm.movement()));
        EXPECT_EQ(r.count(Counter::MachineProgramError), 0u);
    }
}
