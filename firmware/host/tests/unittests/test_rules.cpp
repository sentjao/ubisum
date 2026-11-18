// Rules of spec 5.2, section 12, tests 3-17 (scenarios are in test_scenarios.cpp).

#include "Rig.h"
#include "core/loop/LoopConfig.h"
#include "core/loop/TimerTable.h"
#include <gtest/gtest.h>
#include <type_traits>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

MachineSnapshot snapshotOf(State s, Movement m, StateReasons reasons, StateReason primary) {
    MachineSnapshot n;
    n.position.emplace();
    n.position->state = s;
    n.position->movement = m;
    n.position->reasons = reasons;
    n.position->primaryReason = primary;
    return n;
}

} // namespace

// ---------------------------------------------------------------------------
// Test 3: stale numbers.

TEST(Stale, LateAnswerOfAnOldSearchIsIgnored) {
    Rig r;
    r.toCheckMoving();
    const AuthOp first = r.sm.fields().authOp;
    r.advance(3);
    r.motionStopped();
    r.fire(TimerType::CheckLimit);  // Short: Incident and back to Guard at once.
    r.expectPosition(State::Guard, Movement::Stopped);
    r.motionStarted();              // A new Check, a new search.
    ASSERT_NE(r.sm.fields().authOp, first);

    const uint32_t ignored = r.count(Counter::IgnoredEvents);
    r.handle(Event::createMovementAllowed(first, KeyKind::Token, 7));
    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored + 1);
    r.expectPosition(State::Check, Movement::Moving);
}

TEST(Stale, TimerCancelledAfterLayOutIsIgnored) {
    // Trip / Stopped: Autosleep came due at the 60th second and was laid out,
    // but MotionStarted came first and cancelled it (spec 5.2, section 6).
    Rig r;
    r.toTripStopped();
    r.advance(60);
    r.motionStarted();
    r.expectPosition(State::Check, Movement::Moving);
    const uint32_t ignored = r.count(Counter::IgnoredEvents);
    r.handle(Event::createTimer(TimerType::Autosleep));
    r.expectPosition(State::Check, Movement::Moving);
    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored + 1);
}

TEST(Stale, DeepSleepKeepsTheTimerTable) {
    Rig r;
    r.toIncidentStopped();
    r.deepSleepWake();

    const uint32_t ignored = r.count(Counter::IgnoredEvents);
    r.handle(Event::createTimer(TimerType::Still));  // Not due yet: stale.
    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored + 1);
    EXPECT_TRUE(r.timers.armed(TimerType::Still));  // A stale notice leaves the entry.

    r.fire(TimerType::Still);  // The current one.
    r.expectPosition(State::Incident, Movement::Stopped1Min);
}

// H2: a notice handled once; a second notice of the same arming finds the
// entry re-armed for later and is ignored -- one HEARTBEAT, not two.
TEST(Stale, SecondNoticeOfTheSameArmingIsIgnored) {
    Rig r;
    r.toGuard();
    r.fire(TimerType::Heartbeat);
    ASSERT_EQ(r.outbox.countOf(MessageType::Heartbeat), 1);
    ASSERT_TRUE(r.timers.armed(TimerType::Heartbeat));  // Re-armed by the cell.

    const uint32_t ignored = r.count(Counter::IgnoredEvents);
    r.handle(Event::createTimer(TimerType::Heartbeat));
    EXPECT_EQ(r.outbox.countOf(MessageType::Heartbeat), 1);
    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored + 1);
}

// R1 (review 24.10): the fake's consume() agrees with the real table at the
// tolerance boundary, so the machine tests model an early delivery the way
// the device does.
TEST(FakeTimers, ConsumeMatchesTimerTableAtToleranceBoundary) {
    struct Case { bool armed; int64_t remainingUs; };
    const int64_t tol = static_cast<int64_t>(kExpiryToleranceUs);
    const Case cases[] = {
        {true, tol + 1}, {true, tol}, {true, 1}, {true, 0}, {true, -1'000'000},
        {false, tol + 1}, {false, 0}, {false, -1'000'000},
    };
    for (const Case& c : cases)
    {
        SCOPED_TRACE(std::string(c.armed ? "armed" : "not armed") + ", remaining " +
                     std::to_string(c.remainingUs) + " us");
        Rig r;
        const uint64_t deadline = static_cast<uint64_t>(static_cast<int64_t>(r.clock.now) + c.remainingUs);

        TimerTableData data;
        TimerTable table(data);
        table.clear();
        if (c.armed)
        {
            table.arm(TimerType::Still, deadline);
            r.timers.table[timerIndex(TimerType::Still)] = FakeTimers::Entry{true, deadline};
        }

        EXPECT_EQ(r.timers.consume(TimerType::Still), table.disarmIfExpired(TimerType::Still, r.clock.now));
        EXPECT_EQ(r.timers.armed(TimerType::Still), table.isArmed(TimerType::Still));
    }
}

// H2: Depleted consumes too. An expired entry left in the table would be laid
// out by the loop on every pass and finally dropped as StaleTimerEntry.
TEST(Stale, DepletedConsumesTheEntry) {
    Rig r;
    r.toGuard();
    r.handle(Event::createBatteryReserve());
    ASSERT_EQ(r.sm.powerMode(), PowerMode::Depleted);
    r.timers.table[timerIndex(TimerType::Gnss)] = FakeTimers::Entry{true, r.clock.now};  // Left over.

    r.handle(Event::createTimer(TimerType::Gnss));
    EXPECT_FALSE(r.timers.armed(TimerType::Gnss));
    EXPECT_EQ(r.timers.consumed[timerIndex(TimerType::Gnss)], 1u);
    EXPECT_EQ(r.sm.powerMode(), PowerMode::Depleted);
}

TEST(Stale, DeepSleepWakeWritesAndSendsNothing) {
    Rig r;
    r.toIncidentStopped1Min();
    r.journal.clear();
    r.deepSleepWake();
    EXPECT_TRUE(r.journal.calls.empty()) << r.journal.dump();
    r.expectPosition(State::Incident, Movement::Stopped1Min);
}

// ---------------------------------------------------------------------------
// Test 4: short movement.

TEST(ShortMovement, StopInCheckThenLimit) {
    Rig r;
    r.toCheckMoving();
    r.advance(8);
    r.motionStopped();
    r.fire(TimerType::CheckLimit);  // At 30 s: the wait is not part of the movement.

    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_TRUE(r.sm.reasons().has(StateReason::ShortMovement));
    EXPECT_EQ(r.count(Counter::ShortIncidents), 1u);
    const OutboxItem* closed = r.outbox.last(MessageType::IncidentClosed);
    ASSERT_NE(closed, nullptr);
    EXPECT_EQ(closed->movementDurationMs, 8000u);
    EXPECT_EQ(closed->closeReason, StateReason::ShortMovement);
    EXPECT_EQ(closed->incidentId, r.outbox.last(MessageType::IncidentStart)->incidentId);
    EXPECT_TRUE(r.journal.inOrder({"persist(Guard", "enqueue(IncidentStart", "enqueue(IncidentClosed", "requestSession()"}))
        << r.journal.dump();
    // The incident's number is its INCIDENT_START's, taken before the CLOSED's.
    const OutboxItem* start = r.outbox.last(MessageType::IncidentStart);
    EXPECT_EQ(start->seq, start->incidentId);
    EXPECT_GT(closed->seq, start->seq);
}

TEST(ShortMovement, InIncidentBeforeThreshold) {
    Rig r;
    r.config.config.keyCheckLimitUs = secondsToUs(5);  // Incident while moving, after 5 s.
    r.toCheckMoving();
    r.fire(TimerType::CheckLimit);
    r.expectPosition(State::Incident, Movement::Moving);
    EXPECT_FALSE(r.sm.fields().movementConfirmed);
    ASSERT_TRUE(r.timers.armed(TimerType::MovementConfirm));
    r.advance(5);  // 10 s of movement in total.
    r.motionStopped();
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.outbox.last(MessageType::IncidentClosed)->movementDurationMs, 10000u);
}

TEST(ShortMovement, InIncidentAfterThresholdStays) {
    Rig r;
    r.config.config.keyCheckLimitUs = secondsToUs(5);
    r.toCheckMoving();
    r.fire(TimerType::CheckLimit);
    r.fire(TimerType::MovementConfirm);  // 20 s from the start.
    EXPECT_TRUE(r.sm.fields().movementConfirmed);
    EXPECT_TRUE(r.snapshots.stored->movementConfirmed);  // Written at once (finding N8).
    r.motionStopped();
    r.expectPosition(State::Incident, Movement::Stopped);
}

TEST(ShortMovement, LongMovementThenShortJerkStays) {
    Rig r;
    r.toIncidentStopped();  // The first stop after a long movement.
    r.motionStarted();
    r.advance(2);
    r.motionStopped();
    r.expectPosition(State::Incident, Movement::Stopped);
}

// A reset in the first seconds of an incident movement, then a short stop:
// the incident may close as short. Known and accepted (decision 16.10): the
// bike is back in Guard, and if the thief rides on, the next Check opens a
// new incident - the cost is one Check of delay, not a lost theft.
TEST(ShortMovement, ResetEarlyInMovementMayCloseAsShort) {
    Rig r;
    r.config.config.keyCheckLimitUs = secondsToUs(5);
    r.toCheckMoving();
    r.fire(TimerType::CheckLimit);
    r.reset();
    r.expectPosition(State::Incident, Movement::Stopped);  // Start unknown after the reset.
    EXPECT_FALSE(r.sm.fields().motionStartValid);
    // The bike goes on moving: the sensor reports a new start.
    r.motionStarted();
    r.advance(3);
    r.motionStopped();
    r.expectPosition(State::Guard, Movement::Stopped);
    // And the thief rides on: a new Check, then a new incident.
    r.motionStarted();
    r.fire(TimerType::CheckLimit);
    EXPECT_EQ(r.sm.state(), State::Incident);
}

// The stop at the reset itself never closes: without a new start there is no
// movement to measure.
TEST(ShortMovement, ResetDuringMovementWithoutNewStartStays) {
    Rig r;
    r.config.config.keyCheckLimitUs = secondsToUs(5);
    r.toCheckMoving();
    r.fire(TimerType::CheckLimit);
    r.reset();
    r.advance(120);
    r.fire(TimerType::Still);
    r.expectPosition(State::Incident, Movement::Stopped1Min);
}

TEST(ShortMovement, ConfirmedSurvivesResetThenShortMoveStays) {
    Rig r;
    r.config.config.keyCheckLimitUs = secondsToUs(5);
    r.toCheckMoving();
    r.fire(TimerType::CheckLimit);
    r.fire(TimerType::MovementConfirm);
    r.reset();
    EXPECT_TRUE(r.sm.fields().movementConfirmed);
    r.motionStarted();
    r.advance(3);
    r.motionStopped();
    EXPECT_EQ(r.sm.state(), State::Incident);
}

TEST(ShortMovement, ThresholdAboveLimitConfirmsByTimer) {
    Rig r;
    r.config.config.consistentMovementUs = secondsToUs(45);  // > keyCheckLimitS
    r.toCheckMoving();
    r.fire(TimerType::CheckLimit);  // 30 s
    EXPECT_FALSE(r.sm.fields().movementConfirmed);
    ASSERT_TRUE(r.timers.armed(TimerType::MovementConfirm));
    EXPECT_EQ(r.timers.deadline(TimerType::MovementConfirm) - r.clock.now, secondsToUs(15));
    r.fire(TimerType::MovementConfirm);
    EXPECT_TRUE(r.sm.fields().movementConfirmed);
}

TEST(ShortMovement, TamperDuringShortMovementStays) {
    Rig r;
    r.toCheckMoving();
    r.advance(2);
    r.handle(Event::createTamperA());
    r.advance(2);
    r.motionStopped();
    EXPECT_EQ(r.sm.state(), State::Incident);
}

TEST(ShortMovement, TripRecheckIncidentIsNeverShort) {
    Rig r;
    r.toTripMoving();
    r.fire(TimerType::TripRecheck);  // 5 min of riding: the start is kept.
    r.motionStopped();               // Stopped at once.
    r.fire(TimerType::CheckLimit);
    r.expectPosition(State::Incident, Movement::Stopped);
    EXPECT_TRUE(r.sm.fields().movementConfirmed);
}

// ---------------------------------------------------------------------------
// Test 5: independence of order.

TEST(Order, TamperAndStolenGiveTheSameResult) {
    Rig a;
    a.toGuard();
    a.handle(Event::createTamperA());
    a.command(EventType::CmdStolen);

    Rig b;
    b.toGuard();
    b.command(EventType::CmdStolen);
    b.handle(Event::createTamperA());

    StateReasons both = StateReasons::of(StateReason::TamperA);
    both.add(StateReason::Stolen);
    EXPECT_EQ(a.sm.reasons(), both);
    EXPECT_EQ(b.sm.reasons(), both);
    EXPECT_EQ(a.sm.fields().incidentId, b.sm.fields().incidentId);
}

TEST(Order, AllowedAndTamperInCheck) {
    Rig a;
    a.toCheckMoving();
    a.keyFound();
    a.handle(Event::createTamperA());

    Rig b;
    b.toCheckMoving();
    const AuthOp op = b.sm.fields().authOp;
    b.handle(Event::createTamperA());
    b.handle(Event::createMovementAllowed(op, KeyKind::Token, 7));  // Late: the search was cancelled.

    EXPECT_EQ(a.sm.state(), State::Incident);
    EXPECT_EQ(b.sm.state(), State::Incident);
    EXPECT_EQ(a.sm.reasons(), b.sm.reasons());
}

// The one pair that MUST give different results (HLD section 5.3, N10).
TEST(Order, KeyAndStolenInIncidentDiffer) {
    // Key first: Trip, then STOLEN starts a new incident.
    Rig a;
    a.toIncidentStopped();
    a.motionStarted();
    const IncidentId first = a.sm.fields().incidentId;
    a.keyFound();
    EXPECT_EQ(a.sm.state(), State::Trip);
    a.command(EventType::CmdStolen);
    EXPECT_EQ(a.sm.state(), State::Incident);
    EXPECT_EQ(a.sm.reasons(), StateReasons::of(StateReason::Stolen));
    EXPECT_NE(a.sm.fields().incidentId, first);

    // STOLEN first: {NoKey, Stolen}, the late key is ignored.
    Rig b;
    b.toIncidentStopped();
    b.motionStarted();
    const AuthOp op = b.sm.fields().authOp;
    b.command(EventType::CmdStolen);
    b.handle(Event::createMovementAllowed(op, KeyKind::Token, 7));
    EXPECT_EQ(b.sm.state(), State::Incident);
    EXPECT_TRUE(b.sm.reasons().has(StateReason::NoKey));
    EXPECT_TRUE(b.sm.reasons().has(StateReason::Stolen));
}

// ---------------------------------------------------------------------------
// Test 6: start - every row of the restore table (spec 5.2, section 8).

TEST(Start, FreshDeviceIsSetupWithSensorOff) {
    Rig r;
    r.startFresh();
    r.expectPosition(State::Setup, Movement::Stopped);
    EXPECT_EQ(r.journal.calls, (std::vector<std::string>{
        "persist(Setup/Stopped {Unbound} #0 cmd=0)",
        "sensor(Off,Guard)",
    }));
}

TEST(Start, BrownoutLimitFreezesWithoutRadio) {
    Rig r;
    r.toIncidentStopped1Min();
    r.journal.clear();
    r.reset(ResetReason::Brownout, true);
    r.expectPosition(State::Incident, Movement::Stopped1Min);
    EXPECT_EQ(r.sm.powerMode(), PowerMode::Depleted);
    EXPECT_EQ(r.sm.fields().depletedCause, DepletedCause::Brownouts);
    EXPECT_FALSE(r.journal.has("enqueue"));
    EXPECT_FALSE(r.journal.has("requestSession"));
    EXPECT_TRUE(r.journal.has("cancelAll()"));
    EXPECT_TRUE(r.journal.has("sensor(Off"));
}

TEST(Start, DepletedSnapshotStaysDepleted) {
    Rig r;
    r.toGuard();
    r.handle(Event::createBatteryReserve());
    r.journal.clear();
    r.reset();
    EXPECT_EQ(r.sm.powerMode(), PowerMode::Depleted);
    EXPECT_FALSE(r.journal.has("persist"));
    EXPECT_FALSE(r.journal.has("enqueue"));
}

TEST(Start, UnboundStaysSetupWithoutMessages) {
    Rig r;
    r.startFresh();
    r.journal.clear();
    r.reset(ResetReason::PowerOn);
    r.expectPosition(State::Setup, Movement::Stopped);
    EXPECT_FALSE(r.journal.has("enqueue"));
}

TEST(Start, IncidentIsRestoredStopped) {
    Rig r;
    r.toIncidentMoving();
    const IncidentId id = r.sm.fields().incidentId;
    r.journal.clear();
    r.reset(ResetReason::Brownout);

    r.expectPosition(State::Incident, Movement::Stopped);
    EXPECT_EQ(r.sm.fields().incidentId, id);
    EXPECT_TRUE(r.sm.fields().movementConfirmed);
    EXPECT_EQ(r.sm.fields().incidentTxStep, 0u);
    EXPECT_TRUE(r.timers.armed(TimerType::Still));
    EXPECT_TRUE(r.timers.armed(TimerType::Heartbeat));
    EXPECT_FALSE(r.timers.armed(TimerType::Gnss));  // Stopped: the point comes with step 0.
    EXPECT_TRUE(r.timers.armed(TimerType::IncidentTx));
    const OutboxItem* start = r.outbox.last(MessageType::IncidentStart);
    ASSERT_NE(start, nullptr);
    EXPECT_EQ(start->incidentId, id);  // The same number: the cloud knows it.
    EXPECT_EQ(start->keySeenAgoS, kKeySeenUnknown);
    const OutboxItem* hello = r.outbox.last(MessageType::Hello);
    ASSERT_NE(hello, nullptr);
    EXPECT_EQ(hello->state, State::Incident);
    EXPECT_EQ(hello->helloReason, HelloReason::Reset);
    EXPECT_EQ(hello->resetReason, ResetReason::Brownout);
    EXPECT_TRUE(r.journal.inOrder({"persist(Incident/Stopped", "enqueue(IncidentStart", "enqueue(Hello", "requestSession()"}))
        << r.journal.dump();
}

TEST(Start, Stopped1MinIsKept) {
    Rig r;
    r.toIncidentStopped1Min();
    r.reset();
    r.expectPosition(State::Incident, Movement::Stopped1Min);
    EXPECT_FALSE(r.timers.armed(TimerType::Still));
}

TEST(Start, TripBecomesGuardBoot) {
    for (int i = 0; i < 4; ++i) {
        Rig r;
        switch (i) {
            case 0: r.toGuard(); break;
            case 1: r.toCheckMoving(); break;
            case 2: r.toTripMoving(); break;
            default: r.toService(); break;
        }
        r.reset(ResetReason::Watchdog);
        SCOPED_TRACE(i);
        r.expectPosition(State::Guard, Movement::Stopped);
        EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::Boot));
        EXPECT_EQ(r.outbox.last(MessageType::Hello)->resetReason, ResetReason::Watchdog);
        EXPECT_EQ(r.sensor.mode, SensorMode::WaitStart);
        EXPECT_FALSE(r.timers.armed(TimerType::ParkingFix));
    }
}

// Finding N1: HELLO is telemetry, so after a restore HEARTBEAT is a full
// interval away - never at once, however long the device was silent.
TEST(Start, HeartbeatFullIntervalAfterRestore) {
    Rig r;
    r.toGuard();
    r.advance(3 * 24 * 3600);  // Three days without telemetry.
    r.journal.clear();
    r.reset();
    EXPECT_EQ(r.timers.deadline(TimerType::Heartbeat) - r.clock.now, FakeCommPolicy::kHeartbeatUs);
    EXPECT_EQ(r.journal.countOf("enqueue(Hello"), 1);
    EXPECT_EQ(r.journal.countOf("enqueue(Heartbeat"), 0);
}

// Finding N3: a postponed HEARTBEAT is not sent after a restore: HELLO
// replaces it, and the next one is a full interval away (draft 3, 9.1).
// Step 2: postponed is "not armed", there is no flag to check.
TEST(Start, PostponedHeartbeatReplacedByHello) {
    Rig r;
    r.toTripMoving();
    r.fire(TimerType::Heartbeat);
    ASSERT_FALSE(r.timers.armed(TimerType::Heartbeat));  // Postponed.
    r.journal.clear();
    r.reset();
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.timers.deadline(TimerType::Heartbeat) - r.clock.now, FakeCommPolicy::kHeartbeatUs);
    EXPECT_EQ(r.journal.countOf("enqueue(Hello"), 1);
    EXPECT_EQ(r.journal.countOf("enqueue(Heartbeat"), 0);
}

// A postponed HEARTBEAT changes nothing in flash: postponing is only the
// timer table (decision 16.10; draft 3, section 9).
TEST(Start, PostponedHeartbeatDoesNotWriteSnapshot) {
    Rig r;
    r.toTripMoving();
    const int writes = r.snapshots.writes;
    r.fire(TimerType::Heartbeat);
    EXPECT_EQ(r.snapshots.writes, writes);
}

// ---------------------------------------------------------------------------
// Test 7: closing an incident (spec 5.2, section 4.3).

TEST(Close, KeyOnStartClosesNoKey) {
    Rig r;
    r.toIncidentStopped1Min();
    r.motionStarted();
    ASSERT_TRUE(r.auth.isSearching());
    r.keyFound(KeyKind::Phone, 3);
    r.expectPosition(State::Trip, Movement::Moving);
    EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::Phone));
    const OutboxItem* closed = r.outbox.last(MessageType::IncidentClosed);
    ASSERT_NE(closed, nullptr);
    EXPECT_EQ(closed->closeReason, StateReason::Phone);
    EXPECT_EQ(closed->keyId, 3u);
    EXPECT_FALSE(r.journal.has("retireBrokenLoops"));
    EXPECT_EQ(r.count(Counter::IncidentsClosedByKey), 1u);
}

TEST(Close, KeyClosesTamperAndRetiresLoops) {
    Rig r;
    r.toGuard();
    r.handle(Event::createTamperA());
    r.motionStarted();
    r.journal.clear();
    r.keyFound();
    EXPECT_EQ(r.sm.state(), State::Trip);
    EXPECT_TRUE(r.journal.inOrder({"retireBrokenLoops()", "persist(Trip", "enqueue(IncidentClosed", "requestSession()"}))
        << r.journal.dump();
}

TEST(Close, NoSearchAfterStolen) {
    Rig r;
    r.toIncidentStopped();
    r.command(EventType::CmdStolen);
    r.motionStarted();
    EXPECT_FALSE(r.auth.isSearching());
    EXPECT_EQ(r.sm.fields().authOp, 0u);
}

TEST(Close, NoSearchWhileStopped) {
    Rig r;
    r.toIncidentStopped1Min();
    EXPECT_FALSE(r.journal.has("requestCheck(2)"));
    EXPECT_FALSE(r.auth.isSearching());
}

TEST(Close, SearchLimitOnTheMoveNoNewSearch) {
    Rig r;
    r.toIncidentStopped();
    r.motionStarted();
    r.fire(TimerType::CheckLimit);
    EXPECT_FALSE(r.auth.isSearching());
    EXPECT_EQ(r.count(Counter::KeySearchStopped), 1u);
    r.expectPosition(State::Incident, Movement::Moving);
    r.advance(60);
    EXPECT_FALSE(r.auth.isSearching());  // Until the next start.
}

TEST(Close, UnverifiableStopsSearch) {
    Rig r;
    r.toIncidentStopped();
    r.motionStarted();
    r.unverifiable();
    EXPECT_FALSE(r.auth.isSearching());
    EXPECT_EQ(r.sm.state(), State::Incident);
}

TEST(Close, OwnerClosesStoppedToGuard) {
    Rig r;
    r.toIncidentStopped();
    const CmdSeq seq = r.command(EventType::CmdCloseIncident);
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::ClosedByOwner));
    EXPECT_FALSE(r.timers.armed(TimerType::ParkingFix));
    EXPECT_EQ(r.snapshots.stored->lastCmdSeq, seq);
    EXPECT_TRUE(r.journal.inOrder({"persist(Guard", "enqueue(IncidentClosed", "ack(", "requestSession()"}))
        << r.journal.dump();
}

TEST(Close, OwnerClosesMovingToCheckThenNewIncident) {
    Rig r;
    r.toIncidentMoving();
    const IncidentId first = r.sm.fields().incidentId;
    r.command(EventType::CmdCloseIncident);
    r.expectPosition(State::Check, Movement::Moving);
    ASSERT_TRUE(r.auth.isSearching());
    r.fire(TimerType::CheckLimit);
    EXPECT_EQ(r.sm.state(), State::Incident);
    EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::NoKey));
    EXPECT_NE(r.sm.fields().incidentId, first);
}

TEST(Close, OwnerClosesMovingKeyFoundTrip) {
    Rig r;
    r.toIncidentMoving();
    r.command(EventType::CmdCloseIncident);
    r.keyFound();
    r.expectPosition(State::Trip, Movement::Moving);
}

// The number is checked first: a close command for another incident is a
// late repeat -- ACK without action, carrying the current number.
TEST(Close, AnotherIncidentNumberAcksWithoutAction) {
    Rig r;
    r.toIncidentStopped();
    const IncidentId current = r.sm.fields().incidentId;
    const StateReasons reasons = r.sm.reasons();
    r.journal.clear();
    const CmdSeq seq = r.closeIncident(current + 1);
    r.expectPosition(State::Incident, Movement::Stopped);
    EXPECT_EQ(r.sm.reasons(), reasons);
    EXPECT_EQ(r.sm.fields().incidentId, current);
    EXPECT_EQ(r.sm.lastCmdSeq(), seq);
    EXPECT_TRUE(r.journal.has("ack(" + std::to_string(seq) + ") #" + std::to_string(current))) << r.journal.dump();
    EXPECT_FALSE(r.journal.has("enqueue(IncidentClosed"));
}

// CLOSE_INCIDENT(12) in incident 13 with Stolen: the number decides, not the
// theft -- ACK without action, not NACK.
TEST(Close, NumberIsCheckedBeforeStolen) {
    Rig r;
    r.toGuard();
    r.command(EventType::CmdStolen);
    const IncidentId current = r.sm.fields().incidentId;
    ASSERT_TRUE(r.sm.reasons().has(StateReason::Stolen));
    r.journal.clear();
    const CmdSeq seq = r.closeIncident(current - 1);
    EXPECT_TRUE(r.journal.has("ack(" + std::to_string(seq) + ") #" + std::to_string(current))) << r.journal.dump();
    EXPECT_FALSE(r.journal.has("nack("));
    EXPECT_EQ(r.sm.state(), State::Incident);
}

// A declared theft is not closed by CLOSE_INCIDENT: NACK Stolen, and nothing
// else changes -- movement, the ladder, timers, no key search.
TEST(Close, CloseIncidentDoesNotCloseADeclaredTheft) {
    Rig r;
    r.toIncidentMoving();
    r.command(EventType::CmdStolen);
    const IncidentId current = r.sm.fields().incidentId;
    const StateReasons reasons = r.sm.reasons();
    const uint8_t step = r.sm.fields().incidentTxStep;
    const uint64_t entered = r.sm.fields().stateEnteredUs;
    r.journal.clear();
    const CmdSeq seq = r.closeIncident(current);
    r.expectPosition(State::Incident, Movement::Moving);
    EXPECT_EQ(r.sm.reasons(), reasons);
    EXPECT_EQ(r.sm.fields().incidentTxStep, step);
    EXPECT_EQ(r.sm.fields().stateEnteredUs, entered);
    EXPECT_EQ(r.sm.lastCmdSeq(), seq);
    EXPECT_FALSE(r.auth.isSearching());
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",Stolen) #" + std::to_string(current)))
        << r.journal.dump();
    for (const char* call : {"arm(", "cancel(", "cancelAll(", "requestCheck(", "enqueue(", "requestSession("})
    {
        EXPECT_FALSE(r.journal.has(call)) << call << "\n" << r.journal.dump();
    }
}

// CLOSE_STOLEN closes whatever the reasons, with every closing action.
TEST(Close, CloseStolenClosesADeclaredTheft) {
    Rig r;
    r.toGuard();
    r.handle(Event::createTamperA());
    r.command(EventType::CmdStolen);
    const IncidentId current = r.sm.fields().incidentId;
    ASSERT_TRUE(r.sm.reasons().has(StateReason::Stolen));
    const uint32_t closed0 = r.count(Counter::IncidentsClosedByOwner);
    r.journal.clear();
    const CmdSeq seq = r.closeStolen(current);
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::ClosedByOwner));
    EXPECT_EQ(r.sm.lastCmdSeq(), seq);
    EXPECT_EQ(r.outbox.last(MessageType::IncidentClosed)->closeReason, StateReason::ClosedByOwner);
    EXPECT_EQ(r.count(Counter::IncidentsClosedByOwner), closed0 + 1);
    EXPECT_TRUE(r.journal.has("retireBrokenLoops()")) << r.journal.dump();
    EXPECT_TRUE(r.journal.inOrder({"persist(Guard", "enqueue(IncidentClosed", "ack(" + std::to_string(seq) + ")",
                                   "requestSession()"}))
        << r.journal.dump();
    EXPECT_FALSE(r.journal.has("ack(" + std::to_string(seq) + ") #")) << "an ACK after the close names no incident";
}

TEST(Close, CloseStolenMovingGoesToCheck) {
    Rig r;
    r.toIncidentMoving();
    r.command(EventType::CmdStolen);
    r.closeStolen(r.sm.fields().incidentId);
    r.expectPosition(State::Check, Movement::Moving);
    EXPECT_TRUE(r.auth.isSearching());
}

TEST(Close, CloseStolenForAnotherIncidentAcksWithoutAction) {
    Rig r;
    r.toGuard();
    r.command(EventType::CmdStolen);
    const IncidentId current = r.sm.fields().incidentId;
    r.journal.clear();
    const CmdSeq seq = r.closeStolen(current + 1);
    EXPECT_EQ(r.sm.state(), State::Incident);
    EXPECT_TRUE(r.sm.reasons().has(StateReason::Stolen));
    EXPECT_TRUE(r.journal.has("ack(" + std::to_string(seq) + ") #" + std::to_string(current))) << r.journal.dump();
}

TEST(Close, CloseStolenOutsideIncidentAcksWithoutAction) {
    Rig r;
    r.toTripStopped();
    const CmdSeq seq = r.closeStolen(7);
    r.expectPosition(State::Trip, Movement::Stopped);
    EXPECT_EQ(r.sm.lastCmdSeq(), seq);
    EXPECT_TRUE(r.journal.has("ack(" + std::to_string(seq) + ")"));
    EXPECT_FALSE(r.journal.has("ack(" + std::to_string(seq) + ") #")) << "no incident, no number";
}

// Unrestored comes only in a snapshot a newer firmware wrote for this one: the
// stored snapshot is changed by hand and read at a reset. The incident has not
// stopped since it began, so its first stop may still be a short movement.
static void restoreIncidentWith(Rig& r, StateReasons reasons, StateReason primary) {
    r.toIncidentStopped();
    ASSERT_TRUE(r.snapshots.stored.has_value());
    ASSERT_TRUE(r.snapshots.stored->position.has_value());
    r.snapshots.stored->position->reasons = reasons;
    r.snapshots.stored->position->primaryReason = primary;
    r.snapshots.stored->movementConfirmed = false;
    r.reset();
    ASSERT_EQ(r.sm.state(), State::Incident);
    ASSERT_EQ(r.sm.reasons(), reasons);
}

// The same short movement after the same restore: an incident with no key
// closes, one with Unrestored does not -- Unrestored is not of the "no key"
// class, it hides a reason this image could not act on.
TEST(Close, ShortMovementDoesNotCloseAnUnrestoredIncident) {
    for (const StateReason reason : {StateReason::NoKey, StateReason::Unrestored})
    {
        SCOPED_TRACE(reasonName(reason));
        Rig r;
        restoreIncidentWith(r, StateReasons::of(reason), reason);
        const IncidentId id = r.sm.fields().incidentId;
        r.motionStarted();
        r.advance(1);
        r.motionStopped();
        if (reason == StateReason::NoKey)
        {
            EXPECT_EQ(r.sm.state(), State::Guard) << "the control did not close: not a short movement";
            continue;
        }
        EXPECT_EQ(r.sm.state(), State::Incident);
        EXPECT_EQ(r.sm.fields().incidentId, id);
        EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::Unrestored));
        EXPECT_EQ(r.outbox.last(MessageType::IncidentClosed), nullptr);
    }
}

// The key at a start closes it, as any incident without a declared theft.
TEST(Close, KeyOnStartClosesAnUnrestoredIncident) {
    Rig r;
    restoreIncidentWith(r, StateReasons::of(StateReason::Unrestored), StateReason::Unrestored);
    r.motionStarted();
    ASSERT_TRUE(r.auth.isSearching());
    r.keyFound();
    r.expectPosition(State::Trip, Movement::Moving);
    ASSERT_NE(r.outbox.last(MessageType::IncidentClosed), nullptr);
}

// With Stolen beside it the key does not close it; CLOSE_STOLEN does.
TEST(Close, StolenWithUnrestoredClosesOnlyByCloseStolen) {
    Rig r;
    StateReasons reasons = StateReasons::of(StateReason::Stolen);
    reasons.add(StateReason::Unrestored);
    restoreIncidentWith(r, reasons, StateReason::Stolen);
    r.motionStarted();
    EXPECT_FALSE(r.auth.isSearching()) << "a key search with Stolen";
    r.motionStopped();
    EXPECT_EQ(r.sm.state(), State::Incident);
    const CmdSeq refused = r.closeIncident(r.sm.fields().incidentId);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(refused) + ",Stolen)")) << r.journal.dump();
    r.closeStolen(r.sm.fields().incidentId);
    r.expectPosition(State::Guard, Movement::Stopped);
}

// ---------------------------------------------------------------------------
// Test 8: antenna loops.

TEST(Tamper, RepeatSameAntennaIsSilent) {
    Rig r;
    r.toGuard();
    r.handle(Event::createTamperA());
    r.journal.clear();
    r.handle(Event::createTamperA());
    EXPECT_TRUE(r.journal.calls.empty()) << r.journal.dump();
    EXPECT_EQ(r.count(Counter::RepeatedTamper), 1u);

    r.handle(Event::createTamperB());
    EXPECT_TRUE(r.journal.has("enqueue(Tamper"));
    EXPECT_TRUE(r.journal.has("requestSession()"));
}

// ---------------------------------------------------------------------------
// Test 9: order of writes (spec 5.2, section 9.4).

TEST(WriteOrder, EnteringIncident) {
    Rig r;
    r.toCheckMoving();
    r.journal.clear();
    const std::string incident = "#" + std::to_string(r.outbox.nextSeq);
    r.fire(TimerType::CheckLimit);
    EXPECT_TRUE(r.journal.inOrder({"takeSeq()", "cancelCheck(", "persist(Incident/Moving {NoKey} " + incident,
                                   "enqueue(IncidentStart " + incident, "arm(Gnss", "requestSession()"}))
        << r.journal.dump();
    EXPECT_EQ(r.journal.calls.back(), "requestSession()");
}

TEST(WriteOrder, CommandSnapshotBeforeAck) {
    Rig r;
    r.toIncidentStopped();
    r.journal.clear();
    const CmdSeq seq = r.command(EventType::CmdStolen);
    char persist[64];
    std::snprintf(persist, sizeof persist, "persist(Incident/Stopped {NoKey,Stolen} #%u cmd=%u)",
                  r.sm.fields().incidentId, seq);
    char ack[32];
    std::snprintf(ack, sizeof ack, "ack(%u)", seq);
    EXPECT_TRUE(r.journal.inOrder({persist, ack})) << r.journal.dump();
}

TEST(WriteOrder, ClosedInTripStillSends) {
    Rig r;
    r.toIncidentStopped();
    r.motionStarted();
    r.journal.clear();
    r.keyFound();
    EXPECT_EQ(r.sm.state(), State::Trip);
    EXPECT_EQ(r.journal.calls.back(), "requestSession()");  // Finding N3.
}

TEST(WriteOrder, PersistFailureStillSends) {
    Rig r;
    r.toCheckMoving();
    r.snapshots.fail = true;
    r.fire(TimerType::CheckLimit);
    EXPECT_EQ(r.count(Counter::PersistFailed), 1u);
    EXPECT_TRUE(r.journal.has("enqueue(IncidentStart"));
    // The next commit tries again.
    r.snapshots.fail = false;
    r.fire(TimerType::Gnss);
    EXPECT_EQ(r.snapshots.stored->position->state, State::Incident);
}

// ---------------------------------------------------------------------------
// Test 10: the Check limit.

TEST(CheckLimit, FiresBeforeWatchdog) {
    Rig r;
    r.toCheckMoving();
    EXPECT_EQ(r.timers.deadline(TimerType::CheckLimit) - r.clock.now, secondsToUs(30));
    r.fire(TimerType::CheckLimit);
    EXPECT_EQ(r.sm.state(), State::Incident);
}

TEST(CheckLimit, NotExtendedByMovementChanges) {
    Rig r;
    r.toCheckMoving();
    const uint64_t deadline = r.timers.deadline(TimerType::CheckLimit);
    const AuthOp search = r.sm.fields().authOp;
    const uint32_t checks = r.count(Counter::ChecksTotal);
    r.advance(5);
    r.motionStopped();
    r.advance(5);
    r.motionStarted();
    EXPECT_EQ(r.timers.deadline(TimerType::CheckLimit), deadline);
    // One check, one search: a stop at a traffic light starts neither anew
    // (table document, draft 3, section 4).
    EXPECT_EQ(r.sm.fields().authOp, search);
    EXPECT_EQ(r.count(Counter::ChecksTotal), checks);
    EXPECT_EQ(checks, 1u);
}

TEST(CheckLimit, SetConfigRejected) {
    Rig r;
    r.toGuard();
    r.config.accept = false;
    const CmdSeq seq = r.command(EventType::CmdSetConfig);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",InvalidConfig)"));
    EXPECT_EQ(r.sm.lastCmdSeq(), seq);
}

// ---------------------------------------------------------------------------
// Test 11: the ladder of a stopped incident: 0, 1, 11, 71 minutes.

TEST(Ladder, AbsoluteTimes) {
    Rig r;
    r.toIncidentMoving();
    r.motionStopped();
    EXPECT_FALSE(r.timers.armed(TimerType::Gnss));  // No Gnss while stopped.
    const uint64_t stop = r.clock.now;
    std::vector<uint64_t> sends;
    for (int i = 0; i < 6 && r.timers.armed(TimerType::IncidentTx); ++i) {
        if (r.timers.armed(TimerType::Still) &&
            r.timers.deadline(TimerType::Still) <= r.timers.deadline(TimerType::IncidentTx))
            r.fire(TimerType::Still);
        r.fire(TimerType::IncidentTx);
        sends.push_back((r.clock.now - stop) / 60'000'000ULL);
    }
    EXPECT_EQ(sends, (std::vector<uint64_t>{0, 1, 11, 71}));
    EXPECT_FALSE(r.timers.armed(TimerType::IncidentTx));  // Only Heartbeat after the ladder.
    EXPECT_TRUE(r.timers.armed(TimerType::Heartbeat));
    r.expectPosition(State::Incident, Movement::Stopped1Min);
}

// Decision 16.10: a stopped bike gets one point, at the stop; later steps
// send the same position.
TEST(Ladder, OnePointAtTheStop) {
    Rig r;
    r.toIncidentMoving();
    r.motionStopped();
    r.journal.clear();
    for (int i = 0; i < 4; ++i) r.fire(TimerType::IncidentTx);
    EXPECT_EQ(r.journal.countOf("requestTrackPoint()"), 1);
    EXPECT_EQ(r.journal.countOf("requestSession()"), 4);
    // The point is taken before the session of step 0.
    EXPECT_TRUE(r.journal.inOrder({"requestTrackPoint()", "requestSession()"}));
}

TEST(Ladder, GnssEveryThirtySecondsOnTheMove) {
    Rig r;
    r.toIncidentMoving();
    ASSERT_TRUE(r.timers.armed(TimerType::Gnss));
    r.journal.clear();
    r.fire(TimerType::Gnss);
    EXPECT_TRUE(r.journal.has("requestTrackPoint()"));
    EXPECT_EQ(r.timers.deadline(TimerType::Gnss) - r.clock.now, FakeCommPolicy::kMovingUs);
    r.motionStopped();
    EXPECT_FALSE(r.timers.armed(TimerType::Gnss));
    r.motionStarted();
    EXPECT_TRUE(r.timers.armed(TimerType::Gnss));
}

TEST(Ladder, StillDoesNotChangeTheStep) {
    Rig r;
    r.toIncidentStopped();
    r.fire(TimerType::IncidentTx);  // Step 0 -> 1.
    const uint8_t step = r.sm.fields().incidentTxStep;
    r.fire(TimerType::Still);
    EXPECT_EQ(r.sm.fields().incidentTxStep, step);
}

TEST(Ladder, MovementResetsTheStep) {
    Rig r;
    r.toIncidentStopped();
    r.fire(TimerType::IncidentTx);
    r.fire(TimerType::IncidentTx);
    EXPECT_EQ(r.sm.fields().incidentTxStep, 2u);
    r.motionStarted();
    EXPECT_EQ(r.sm.fields().incidentTxStep, 0u);
    r.motionStopped();
    EXPECT_EQ(r.sm.fields().incidentTxStep, 0u);
    EXPECT_EQ(r.timers.deadline(TimerType::IncidentTx), r.clock.now);  // Step 0: at once.
}

TEST(Ladder, RestoreStartsOver) {
    Rig r;
    r.toIncidentStopped();
    r.fire(TimerType::IncidentTx);
    r.fire(TimerType::IncidentTx);
    r.fire(TimerType::IncidentTx);
    r.reset();
    EXPECT_EQ(r.sm.fields().incidentTxStep, 0u);
    EXPECT_TRUE(r.timers.armed(TimerType::IncidentTx));
}

// ---------------------------------------------------------------------------
// Test 12: Depleted.

// A command that reaches the machine in Depleted broke the processor's
// contract: a fault row and an error line, nothing else -- not an Ign cell,
// and the processor, not the machine, counts commands kept from it.
TEST(Depleted, StolenRefusedThenAcceptedAfterRecovery) {
    Rig r;
    r.toIncidentStopped1Min();
    r.handle(Event::createBatteryReserve());
    const CmdSeq before = r.sm.lastCmdSeq();
    const uint32_t ignored0 = r.count(Counter::IgnoredEvents);
    r.journal.clear();
    r.command(EventType::CmdStolen);
    EXPECT_EQ(r.sm.lastCmdSeq(), before);  // Not accepted.
    EXPECT_TRUE(r.journal.calls.empty());
    EXPECT_EQ(r.faultSink.countContract(ContractViolationKind::CommandInDepleted), 1);
    EXPECT_EQ(r.faultSink.records.size(), 1u);
    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0);
    EXPECT_EQ(r.count(Counter::CommandsInDepleted), 0u);

    r.handle(Event::createBatteryRecovered());
    r.command(EventType::CmdStolen);  // The cloud repeats the same number.
    EXPECT_TRUE(r.sm.reasons().has(StateReason::Stolen));
    EXPECT_EQ(r.sm.lastCmdSeq(), before + 1);
}

TEST(Depleted, FreezeKeepsEverything) {
    Rig r;
    r.toIncidentStopped1Min();
    r.command(EventType::CmdStolen);
    const StateReasons reasons = r.sm.reasons();
    const IncidentId id = r.sm.fields().incidentId;
    r.journal.clear();
    r.handle(Event::createBatteryReserve());

    r.expectPosition(State::Incident, Movement::Stopped1Min);
    EXPECT_EQ(r.sm.reasons(), reasons);
    for (size_t i = 0; i < kTimerTypeCount; ++i)
        EXPECT_FALSE(r.timers.armed(static_cast<TimerType>(i))) << timerName(static_cast<TimerType>(i));
    EXPECT_EQ(r.sensor.mode, SensorMode::Off);
    EXPECT_EQ(r.outbox.countOf(MessageType::BatteryDead), 1);
    EXPECT_EQ(r.outbox.last(MessageType::BatteryDead)->incidentId, id);
    EXPECT_TRUE(r.journal.inOrder({"cancelAll()", "persist(", "enqueue(BatteryDead", "sensor(Off", "requestSession()"}))
        << r.journal.dump();
}

TEST(Depleted, RecoveredIncidentSameNumberOneHello) {
    Rig r;
    r.toIncidentStopped1Min();
    r.command(EventType::CmdStolen);
    const IncidentId id = r.sm.fields().incidentId;
    r.handle(Event::createBatteryReserve());
    const int hellos = r.outbox.countOf(MessageType::Hello);
    r.handle(Event::createBatteryRecovered());

    EXPECT_EQ(r.sm.state(), State::Incident);
    EXPECT_EQ(r.sm.fields().incidentId, id);
    EXPECT_EQ(r.outbox.last(MessageType::IncidentStart)->incidentId, id);
    EXPECT_EQ(r.outbox.countOf(MessageType::Hello), hellos + 1);
    EXPECT_EQ(r.outbox.last(MessageType::Hello)->helloReason, HelloReason::Recovered);
    EXPECT_TRUE(r.timers.armed(TimerType::Heartbeat));
    r.motionStarted();
    EXPECT_FALSE(r.auth.isSearching());  // Stolen.
}

TEST(Depleted, ThroughBrownoutsInsteadOfReserve) {
    Rig r;
    r.toIncidentStopped1Min();
    const IncidentId id = r.sm.fields().incidentId;
    r.reset(ResetReason::Brownout, true);
    EXPECT_EQ(r.sm.powerMode(), PowerMode::Depleted);
    r.handle(Event::createBatteryRecovered());
    EXPECT_EQ(r.sm.state(), State::Incident);
    EXPECT_EQ(r.sm.fields().incidentId, id);
}

TEST(Depleted, TripBecomesGuardCharged) {
    Rig r;
    r.toTripMoving();
    r.handle(Event::createBatteryReserve());
    r.handle(Event::createBatteryRecovered());
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::Charged));
}

TEST(Depleted, SetupWithoutMessages) {
    Rig r;
    r.startFresh();
    r.handle(Event::createBatteryReserve());
    r.handle(Event::createBatteryRecovered());
    EXPECT_TRUE(r.outbox.items.empty());
    r.expectPosition(State::Setup, Movement::Stopped);
}

TEST(Depleted, RecoveredInNormalIsIgnored) {
    Rig r;
    r.toGuard();
    const uint32_t ignored = r.count(Counter::IgnoredEvents);
    r.handle(Event::createBatteryRecovered());
    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored + 1);
}

// ---------------------------------------------------------------------------
// Test 16: firmware update.

TEST(Ota, TimeoutWithoutFinished) {
    Rig r;
    r.toService();
    EXPECT_TRUE(r.journal.has("startUpdate("));
    r.journal.clear();
    r.fire(TimerType::OtaTimeout);
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::OtaFailed));
    EXPECT_EQ(r.outbox.last(MessageType::OtaReport)->ota, OtaOutcome::Timeout);
    EXPECT_TRUE(r.journal.inOrder({"abortUpdate()", "persist(Guard", "enqueue(OtaReport", "requestSession()"}))
        << r.journal.dump();
}

TEST(Ota, LimitTooLongIsRefused) {
    Rig r;
    r.toGuard();
    r.ota.limitUs = kMaxAwakeServiceUs;
    const CmdSeq seq = r.command(EventType::CmdOta);
    EXPECT_EQ(r.sm.state(), State::Guard);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",InvalidLimit)"));
}

TEST(Ota, LowBatteryIsRefused) {
    Rig r;
    r.toGuard();
    r.power.updateAllowed = false;
    const CmdSeq seq = r.command(EventType::CmdOta);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",LowBattery)"));
}

TEST(Ota, NewOtaInServiceIsBusy) {
    Rig r;
    r.toService();
    const CmdSeq seq = r.command(EventType::CmdOta);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",Busy)"));
    EXPECT_EQ(r.sm.state(), State::Service);
}

TEST(Ota, ZeroLimitIsRefused) {
    Rig r;
    r.toGuard();
    r.ota.limitUs = 0;
    const CmdSeq seq = r.command(EventType::CmdOta);
    EXPECT_EQ(r.sm.state(), State::Guard);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",InvalidLimit)")) << r.journal.dump();
    EXPECT_FALSE(r.journal.has("startUpdate("));
}

// Guard checks the limit, then the outbox, then the charge: with items
// waiting, low charge is not reached.
TEST(Ota, UnsentItemsMakeItBusy) {
    Rig r;
    r.toGuard();
    r.outbox.holdsUnsent = true;
    r.power.updateAllowed = false;
    const CmdSeq seq = r.command(EventType::CmdOta);
    EXPECT_EQ(r.sm.state(), State::Guard);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",Busy)")) << r.journal.dump();
    EXPECT_FALSE(r.journal.has("startUpdate("));
}

// Another command of the same reply has left its outcome in the outbox: a
// sane OTA after it is busy, a bad limit is named all the same.
TEST(Ota, AfterAnotherCommandOfTheReply) {
    const struct {
        uint64_t    limitUs;
        const char* reply;
    } cases[] = {
        {0, "InvalidLimit"},
        {kMaxAwakeServiceUs, "InvalidLimit"},
        {kMaxAwakeServiceUs + 1, "InvalidLimit"},
        {5ULL * 60 * 1'000'000, "Busy"},
    };
    for (const auto& c : cases)
    {
        Rig r;
        r.toGuard();
        r.command(EventType::CmdSetConfig);
        r.outbox.holdsUnsent = true;
        r.ota.limitUs = c.limitUs;
        const CmdSeq seq = r.command(EventType::CmdOta);
        EXPECT_EQ(r.sm.state(), State::Guard) << c.limitUs;
        EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + "," + c.reply + ")"))
            << c.limitUs << "\n" << r.journal.dump();
    }
}

// Outside Guard an update never starts, but a bad limit is an error in the
// command itself and is named whatever the state.
TEST(Ota, StolenThenZeroLimitInOneReply) {
    Rig r;
    r.toGuard();
    r.command(EventType::CmdStolen);
    ASSERT_EQ(r.sm.state(), State::Incident);
    r.outbox.holdsUnsent = true;
    r.ota.limitUs = 0;
    const CmdSeq seq = r.command(EventType::CmdOta);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",InvalidLimit)")) << r.journal.dump();
}

TEST(Ota, SaneLimitInIncidentIsBusy) {
    Rig r;
    r.toIncidentStopped();
    const CmdSeq seq = r.command(EventType::CmdOta);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",Busy)")) << r.journal.dump();
    EXPECT_EQ(r.sm.state(), State::Incident);
}

TEST(Ota, LimitAboveTheCeilingInServiceIsInvalid) {
    Rig r;
    r.toService();
    r.ota.limitUs = kMaxAwakeServiceUs + 1;
    const CmdSeq seq = r.command(EventType::CmdOta);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",InvalidLimit)")) << r.journal.dump();
    EXPECT_EQ(r.sm.state(), State::Service);
}

TEST(Ota, SuccessReboots) {
    Rig r;
    r.toService();
    r.journal.clear();
    r.handle(Event::createOtaFinished(OtaOutcome::Success));
    EXPECT_EQ(r.journal.calls.back(), "reboot()");
    EXPECT_FALSE(r.journal.has("abortUpdate"));
}

TEST(Ota, MovementAbortsUpdate) {
    Rig r;
    r.toService();
    r.journal.clear();
    r.motionStarted();
    EXPECT_EQ(r.sm.state(), State::Check);
    EXPECT_TRUE(r.journal.inOrder({"abortUpdate()", "cancel(OtaTimeout)", "persist(Check"})) << r.journal.dump();
}

// ---------------------------------------------------------------------------
// Test 17 and the sensor profile (finding N12).

TEST(Sensor, ProfilesFollowTheAxes) {
    Rig r;
    r.toGuard();
    EXPECT_EQ(r.sensor.mode, SensorMode::WaitStart);
    EXPECT_EQ(r.sensor.profile, SensorProfile::Guard);
    r.motionStarted();
    EXPECT_EQ(r.sensor.mode, SensorMode::WaitStop);
    EXPECT_EQ(r.sensor.profile, SensorProfile::Ride);
    r.fire(TimerType::CheckLimit);
    r.motionStopped();
    EXPECT_EQ(r.sensor.mode, SensorMode::WaitStart);
    EXPECT_EQ(r.sensor.profile, SensorProfile::Ride);
    r.fire(TimerType::Still);
    EXPECT_EQ(r.sensor.profile, SensorProfile::Guard);  // Vibration of a parked bike.
}

// ---------------------------------------------------------------------------
// Note 22, note 23: parking point and postponed heartbeat.

TEST(Parking, FixAfterTripOnly) {
    Rig r;
    r.toTripStopped();
    r.fire(TimerType::Autosleep);
    r.expectPosition(State::Guard, Movement::Stopped);
    ASSERT_TRUE(r.timers.armed(TimerType::ParkingFix));
    r.fire(TimerType::ParkingFix);
    EXPECT_TRUE(r.journal.has("captureParkingPoint()"));
}

TEST(Parking, ShortStopCancelsFixAndPositioning) {
    Rig r;
    r.toTripStopped();
    r.fire(TimerType::Autosleep);
    r.advance(180);
    r.journal.clear();
    r.motionStarted();
    EXPECT_TRUE(r.journal.has("cancel(ParkingFix)"));
    EXPECT_TRUE(r.journal.has("cancelPositioning()"));
}

// Step 2 (draft 3, section 9.2): the deadline in Trip is consumed and not
// re-armed; the entry into Guard arms it for now; the cell sends it and
// re-arms a full interval from handling.
TEST(Heartbeat, PostponedInTripSentInGuard) {
    Rig r;
    r.toTripMoving();
    r.journal.clear();
    r.fire(TimerType::Heartbeat);
    EXPECT_FALSE(r.timers.armed(TimerType::Heartbeat));  // Postponed = not armed.
    EXPECT_EQ(r.outbox.countOf(MessageType::Heartbeat), 0);
    EXPECT_FALSE(r.journal.has("requestSession()"));
    r.motionStopped();
    r.fire(TimerType::Autosleep);
    ASSERT_TRUE(r.timers.armed(TimerType::Heartbeat));
    EXPECT_EQ(r.timers.deadline(TimerType::Heartbeat), r.clock.now);  // Armed for now.
    EXPECT_EQ(r.outbox.countOf(MessageType::Heartbeat), 0);           // The entry only arms.
    r.fire(TimerType::Heartbeat);
    EXPECT_EQ(r.outbox.countOf(MessageType::Heartbeat), 1);
    EXPECT_EQ(r.timers.deadline(TimerType::Heartbeat) - r.clock.now, FakeCommPolicy::kHeartbeatUs);
}

// The binding: HELLO is the telemetry, the first HEARTBEAT a full interval away.
TEST(Heartbeat, ArmedFullIntervalOnBinding) {
    Rig r;
    r.startFresh();
    EXPECT_FALSE(r.timers.armed(TimerType::Heartbeat));
    r.handle(Event::createBindingComplete());
    ASSERT_TRUE(r.timers.armed(TimerType::Heartbeat));
    EXPECT_EQ(r.timers.deadline(TimerType::Heartbeat) - r.clock.now, FakeCommPolicy::kHeartbeatUs);
}

// ---------------------------------------------------------------------------
// keySeenAgoS (part II, 16.9).

TEST(KeySeen, IncidentAfterTripCarriesSeconds) {
    Rig r;
    r.toTripMoving();
    r.fire(TimerType::TripRecheck);  // 5 min of riding.
    r.fire(TimerType::CheckLimit);
    const OutboxItem* start = r.outbox.last(MessageType::IncidentStart);
    ASSERT_NE(start, nullptr);
    EXPECT_EQ(start->keySeenAgoS, 300u + 30u);
    EXPECT_EQ(start->reasons, StateReasons::of(StateReason::NoKey));
}

TEST(KeySeen, SurvivesDeepSleep) {
    Rig r;
    r.toTripStopped();
    r.fire(TimerType::Autosleep);
    r.deepSleepWake();
    r.advance(3600);
    r.motionStarted();
    r.fire(TimerType::CheckLimit);
    EXPECT_EQ(r.outbox.last(MessageType::IncidentStart)->keySeenAgoS, 60u + 3600u + 30u);
}

TEST(KeySeen, UnknownWithoutKey) {
    Rig r;
    r.toIncidentMoving();
    EXPECT_EQ(r.outbox.last(MessageType::IncidentStart)->keySeenAgoS, kKeySeenUnknown);
}

// ---------------------------------------------------------------------------
// Commands: the number moves with every accepted command (HLD 13.3).

TEST(Commands, NumberSavedWithSnapshot) {
    Rig r;
    r.toGuard();
    const CmdSeq seq = r.command(EventType::CmdCloseIncident);
    EXPECT_EQ(r.snapshots.stored->lastCmdSeq, seq);
    EXPECT_TRUE(r.journal.has("ack(" + std::to_string(seq) + ")"));
}

TEST(Commands, CloseOutsideIncidentAcksWithoutAction) {
    Rig r;
    r.toTripMoving();
    const CmdSeq seq = r.command(EventType::CmdCloseIncident);
    r.expectPosition(State::Trip, Movement::Moving);
    EXPECT_TRUE(r.journal.has("ack(" + std::to_string(seq) + ")"));
}

// The processor's refusal: its NACK with the reason and the field; the number
// moves in the snapshot; the position stays.
TEST(Commands, RefusedCommandIsNackedAndMovesTheNumber) {
    Rig r;
    r.toTripMoving();
    const uint64_t entered = r.sm.fields().stateEnteredUs;
    r.journal.clear();
    const CmdSeq seq = r.refused({NackReason::InvalidCommand, InvalidReason::FieldOutOfRange, 3});
    r.expectPosition(State::Trip, Movement::Moving);
    EXPECT_EQ(r.sm.fields().stateEnteredUs, entered);
    EXPECT_EQ(r.sm.lastCmdSeq(), seq);
    EXPECT_EQ(r.snapshots.stored->lastCmdSeq, seq);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",InvalidCommand) FieldOutOfRange field 3"))
        << r.journal.dump();
}

TEST(Commands, UnknownCommandInAnIncidentNamesIt) {
    Rig r;
    r.toIncidentStopped();
    const IncidentId current = r.sm.fields().incidentId;
    const CmdSeq seq = r.refused({NackReason::UnknownCommand, InvalidReason::Undecodable, 0});
    EXPECT_EQ(r.sm.state(), State::Incident);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(seq) + ",UnknownCommand) #" + std::to_string(current)))
        << r.journal.dump();
}

TEST(Commands, SetupIgnoresARefusal) {
    Rig r;
    r.startFresh();
    const uint32_t ignored0 = r.count(Counter::IgnoredEvents);
    r.refused({NackReason::UnknownCommand, InvalidReason::Undecodable, 0});
    EXPECT_EQ(r.sm.lastCmdSeq(), 0u);
    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0 + 1);
    EXPECT_FALSE(r.journal.has("nack("));
}

// Every ACK and NACK after which the device is in an incident names it;
// otherwise no number.
TEST(Commands, OutcomeNamesTheIncidentTheDeviceIsInAfterIt) {
    {
        Rig r;
        r.toGuard();
        const CmdSeq seq = r.command(EventType::CmdStolen);
        const IncidentId opened = r.sm.fields().incidentId;
        ASSERT_NE(opened, 0u);
        EXPECT_TRUE(r.journal.has("ack(" + std::to_string(seq) + ") #" + std::to_string(opened))) << "STOLEN";
    }
    {
        Rig r;
        r.toIncidentStopped();
        const std::string number = " #" + std::to_string(r.sm.fields().incidentId);
        const CmdSeq config = r.command(EventType::CmdSetConfig);
        EXPECT_TRUE(r.journal.has("ack(" + std::to_string(config) + ")" + number)) << "SET_CONFIG";
        const CmdSeq ota = r.command(EventType::CmdOta);
        EXPECT_TRUE(r.journal.has("nack(" + std::to_string(ota) + ",Busy)" + number)) << "OTA";
        const CmdSeq close = r.command(EventType::CmdCloseIncident);
        ASSERT_EQ(r.sm.state(), State::Guard);
        EXPECT_TRUE(r.journal.has("ack(" + std::to_string(close) + ")"));
        EXPECT_FALSE(r.journal.has("ack(" + std::to_string(close) + ") #")) << "CLOSE_INCIDENT";
    }
}

TEST(Commands, SetupIgnoresCommands) {
    Rig r;
    r.startFresh();
    r.command(EventType::CmdCloseIncident);
    EXPECT_EQ(r.sm.lastCmdSeq(), 0u);
}

// Decision 16.10 / open question 13: HELLO after binding is not a reset.
TEST(Commands, HelloAfterBindingIsNotAReset) {
    Rig r;
    r.toGuard();
    const OutboxItem* hello = r.outbox.last(MessageType::Hello);
    ASSERT_NE(hello, nullptr);
    EXPECT_EQ(hello->helloReason, HelloReason::Binding);
}

// A forced-sleep wake is a reset of its own kind, and HELLO names it: the
// machine's reason list has every value the loop knows.
TEST(Commands, HelloAfterForcedSleepNamesIt) {
    Rig r;
    r.toGuard();
    r.reset(ResetReason::ForcedSleep);
    const OutboxItem* hello = r.outbox.last(MessageType::Hello);
    ASSERT_NE(hello, nullptr);
    EXPECT_EQ(hello->helloReason, HelloReason::Reset);
    EXPECT_EQ(hello->resetReason, ResetReason::ForcedSleep);
    EXPECT_EQ(r.sm.state(), State::Guard);
}

// Restore from a snapshot written by hand (no history).
TEST(Start, SnapshotWrittenByHand) {
    Rig r;
    StateReasons reasons = StateReasons::of(StateReason::TamperB);
    reasons.add(StateReason::Stolen);
    MachineSnapshot s = snapshotOf(State::Incident, Movement::Moving, reasons, StateReason::TamperB);
    s.position->incidentId = 5;
    r.snapshots.stored = s;
    r.reset();
    r.expectPosition(State::Incident, Movement::Stopped);
    EXPECT_EQ(r.sm.reasons(), reasons);
    EXPECT_EQ(r.sm.fields().incidentId, 5u);
}

// ---------------------------------------------------------------------------
// Review 1, section 7: gaps.

// A search started on the move survives a stop; the key then closes the
// incident into Trip / Stopped with Autosleep (note 10).
TEST(Close, KeyFoundInStoppedIncident) {
    Rig r;
    r.toIncidentStopped1Min();
    r.motionStarted();
    ASSERT_TRUE(r.auth.isSearching());
    r.advance(5);
    r.motionStopped();
    r.expectPosition(State::Incident, Movement::Stopped);
    ASSERT_TRUE(r.auth.isSearching());  // The stop does not interrupt it.
    r.keyFound();
    r.expectPosition(State::Trip, Movement::Stopped);
    EXPECT_TRUE(r.timers.armed(TimerType::Autosleep));
    EXPECT_FALSE(r.timers.armed(TimerType::TripRecheck));
}

// Test 5: both orders of Autosleep and MotionStarted in Trip / Stopped give
// the same result.
TEST(Order, AutosleepAndMotionStartedInTripStopped) {
    // Autosleep first: Guard, then the start is a new Check.
    Rig a;
    a.toTripStopped();
    a.fire(TimerType::Autosleep);
    a.motionStarted();

    // MotionStarted first: Check; the late Autosleep is stale.
    Rig b;
    b.toTripStopped();
    b.advance(60);
    b.motionStarted();
    b.handle(Event::createTimer(TimerType::Autosleep));

    a.expectPosition(State::Check, Movement::Moving);
    b.expectPosition(State::Check, Movement::Moving);
    EXPECT_EQ(a.sm.reasons(), b.sm.reasons());
}

// TAMPER on a long ride: the movement is already long enough on entry
// (note 13 + section 4.4).
TEST(Tamper, InTripAfterLongRideIsConfirmed) {
    Rig r;
    r.toTripMoving();
    r.advance(60);
    r.handle(Event::createTamperA());
    r.expectPosition(State::Incident, Movement::Moving);
    EXPECT_TRUE(r.sm.fields().movementConfirmed);
    EXPECT_FALSE(r.timers.armed(TimerType::MovementConfirm));
    EXPECT_TRUE(r.outbox.last(MessageType::IncidentStart)->movementConfirmed);
}

// The heaviest plan: a postponed HEARTBEAT, then a short movement from
// Check / Stopped - START and CLOSED in one transition. Until step 2 the entry
// into Guard also sent the postponed HEARTBEAT (three messages); now it only
// arms the timer for now and the HEARTBEAT is the next plan. The plan keeps
// room for three messages.
TEST(Plan, HeaviestTransitionFits) {
    Rig r;
    r.toCheckMoving();
    // Heartbeat comes due right now, in Check: postponed.
    r.timers.makeDue(TimerType::Heartbeat);
    r.handle(Event::createTimer(TimerType::Heartbeat));
    ASSERT_FALSE(r.timers.armed(TimerType::Heartbeat));
    r.advance(5);
    r.motionStopped();             // A short movement.
    r.journal.clear();
    r.fire(TimerType::CheckLimit);
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.journal.countOf("enqueue("), 2) << r.journal.dump();
    EXPECT_TRUE(r.journal.has("arm(Heartbeat,0s)")) << r.journal.dump();
    EXPECT_EQ(r.count(Counter::PlanOverflow), 0u);
}

// ---------------------------------------------------------------------------
// Part II, A5a: the machine is the loop's IMachine; the insurance write before
// sleep (HLD section 4, step 8; F4, F17).

static_assert(std::is_base_of_v<IMachine, StateMachine>, "the loop takes the machine as IMachine");

// A write that failed in a transition is retried before sleep.
TEST(Persist, InsuranceRetriesAFailedWrite) {
    Rig r;
    r.toGuard();
    r.snapshots.fail = true;
    r.motionStarted();                        // Check: the write in commit() fails.
    ASSERT_EQ(r.count(Counter::PersistFailed), 1u);
    ASSERT_EQ(r.snapshots.stored->position->state, State::Guard);

    r.snapshots.fail = false;
    IMachine& machine = r.sm;                 // As the loop calls it.
    machine.persistIfChanged();
    EXPECT_EQ(r.snapshots.stored->position->state, State::Check);
    EXPECT_EQ(r.count(Counter::PersistFailed), 1u);
}

// Unchanged since the last successful write: nothing is written (flash wears).
TEST(Persist, InsuranceWritesNothingWhenUnchanged) {
    Rig r;
    r.toTripMoving();
    const int writes = r.snapshots.writes;
    r.sm.persistIfChanged();
    r.sm.persistIfChanged();
    EXPECT_EQ(r.snapshots.writes, writes);
}

// After a deep-sleep wake the stored snapshot is the written one: the
// insurance write before the next sleep writes nothing.
TEST(Persist, InsuranceAfterDeepSleepWake) {
    Rig r;
    r.toGuard();
    r.deepSleepWake();
    const int writes = r.snapshots.writes;
    r.sm.persistIfChanged();
    EXPECT_EQ(r.snapshots.writes, writes);
}

// ---------------------------------------------------------------------------
// A snapshot without a position: the stored one could not be trusted. The
// machine starts as without a snapshot; the other fields still count.

TEST(Start, NoPositionStartsAsWithoutSnapshot) {
    Rig r;
    MachineSnapshot s;
    s.lastCmdSeq = 40;
    r.snapshots.stored = s;
    r.reset();
    r.expectPosition(State::Setup, Movement::Stopped);
    EXPECT_EQ(r.sm.lastCmdSeq(), 40u);
    EXPECT_FALSE(r.journal.has("enqueue(")) << r.journal.dump();
    ASSERT_TRUE(r.snapshots.stored->position.has_value()) << "the machine's own position is written";
    EXPECT_EQ(r.snapshots.stored->lastCmdSeq, 40u);
}

TEST(Start, WakeWithoutPositionTakesTheRestorePath) {
    Rig r;
    MachineSnapshot s;
    s.lastCmdSeq = 40;
    r.snapshots.stored = s;
    r.deepSleepWake();
    r.expectPosition(State::Setup, Movement::Stopped);
    EXPECT_EQ(r.sm.lastCmdSeq(), 40u);
    // The wake path writes nothing; the restore path writes the position.
    EXPECT_TRUE(r.journal.has("persist(Setup/Stopped {Unbound} #0 cmd=40)")) << r.journal.dump();
}

// ---------------------------------------------------------------------------
// The numbers of a transition's items: taken when it is decided, before the
// snapshot -- a new incident's INCIDENT_START first, its number the
// incident's -- then the others in the order they are queued.

TEST(Numbers, IncidentNumberIsItsStartsNumber) {
    Rig r;
    r.toGuard();
    const ItemSeq next = r.outbox.nextSeq;
    r.journal.clear();
    r.handle(Event::createTamperA());
    const OutboxItem* start = r.outbox.last(MessageType::IncidentStart);
    const OutboxItem* tamper = r.outbox.last(MessageType::Tamper);
    ASSERT_NE(start, nullptr);
    ASSERT_NE(tamper, nullptr);
    EXPECT_EQ(r.sm.fields().incidentId, next);
    EXPECT_EQ(start->seq, next);
    EXPECT_EQ(start->incidentId, next);
    EXPECT_EQ(tamper->incidentId, next);
    EXPECT_GT(tamper->seq, start->seq);
    EXPECT_TRUE(r.journal.inOrder({"takeSeq()=" + std::to_string(next), "takeSeq()", "persist(",
                                   "enqueue(IncidentStart", "enqueue(Tamper"}))
        << r.journal.dump();
}

TEST(Numbers, OutcomeOfACommandThatOpensAnIncidentComesAfterIt) {
    Rig r;
    r.toGuard();
    const ItemSeq next = r.outbox.nextSeq;
    const CmdSeq seq = r.command(EventType::CmdStolen);
    ASSERT_EQ(r.sm.state(), State::Incident);
    EXPECT_EQ(r.sm.fields().incidentId, next);
    EXPECT_EQ(r.outbox.last(MessageType::IncidentStart)->seq, next);
    EXPECT_GT(r.reply.lastItem, next);
    EXPECT_TRUE(r.journal.has("ack(" + std::to_string(seq) + ") #" + std::to_string(next) + " item="))
        << r.journal.dump();
}

TEST(Numbers, RestoredIncidentRepeatsStartUnderTheOldNumber) {
    Rig r;
    r.toIncidentStopped();
    const IncidentId incident = r.sm.fields().incidentId;
    const ItemSeq first = r.outbox.last(MessageType::IncidentStart)->seq;
    r.reset();
    const OutboxItem* start = r.outbox.last(MessageType::IncidentStart);
    ASSERT_NE(start, nullptr);
    EXPECT_EQ(r.sm.fields().incidentId, incident);
    EXPECT_EQ(start->incidentId, incident);
    EXPECT_GT(start->seq, first);
}

// The numbers do not live in the snapshot: an incident lost with a failed
// write does not give its number to the next one.
TEST(Numbers, FailedWriteThenResetGivesTheNextIncidentANewNumber) {
    Rig r;
    r.toGuard();
    r.snapshots.fail = true;
    r.handle(Event::createTamperA());
    ASSERT_EQ(r.sm.state(), State::Incident);
    const IncidentId lost = r.sm.fields().incidentId;
    r.snapshots.fail = false;
    r.reset();                        // The last good snapshot: Guard.
    r.expectPosition(State::Guard, Movement::Stopped);
    r.handle(Event::createTamperA());
    ASSERT_EQ(r.sm.state(), State::Incident);
    EXPECT_GT(r.sm.fields().incidentId, lost);
}
