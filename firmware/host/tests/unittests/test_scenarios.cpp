// Scenarios of HLD section 21.2 and part II, section 19 (spec 5.2, test 14).

#include "Rig.h"
#include <gtest/gtest.h>

using namespace ubisum;
using namespace ubisum::fakes;

// 19.2: the owner walks up with the token and rides away.
TEST(Scenario, OwnerRidesAwayWithToken) {
    Rig r;
    r.toGuard();
    r.journal.clear();
    r.motionStarted();
    EXPECT_EQ(r.journal.calls, (std::vector<std::string>{
        "cancelPositioning()",
        "persist(Check/Moving {Motion} #0 cmd=0)",
        "sensor(WaitStop,Ride)",
        "arm(CheckLimit,30s)",
        "requestCheck(1)",
    })) << r.journal.dump();

    r.journal.clear();
    r.keyFound();
    r.expectPosition(State::Trip, Movement::Moving);
    EXPECT_EQ(r.journal.calls, (std::vector<std::string>{
        "cancelCheck(1)",
        "cancel(CheckLimit)",
        "persist(Trip/Moving {Token} #0 cmd=0)",
        "arm(TripRecheck,300s)",
    })) << r.journal.dump();
    EXPECT_EQ(r.count(Counter::ChecksByToken), 1u);
}

// 19.3: a traffic light. Every stop with a start is a check without radio.
TEST(Scenario, TrafficLight) {
    Rig r;
    r.toTripMoving();
    const int sessions = r.outbox.sessions;
    r.motionStopped();
    EXPECT_TRUE(r.timers.armed(TimerType::Autosleep));
    r.advance(40);
    r.motionStarted();
    r.expectPosition(State::Check, Movement::Moving);
    r.keyFound();
    r.expectPosition(State::Trip, Movement::Moving);
    EXPECT_EQ(r.outbox.sessions, sessions);
}

// 19.4: a thief rides off without a key.
TEST(Scenario, ThiefRidesOff) {
    Rig r;
    r.toCheckMoving();
    r.fire(TimerType::CheckLimit);
    r.expectPosition(State::Incident, Movement::Moving);
    const OutboxItem* start = r.outbox.last(MessageType::IncidentStart);
    ASSERT_NE(start, nullptr);
    EXPECT_TRUE(start->movementConfirmed);  // The cloud may notify at once.
    EXPECT_EQ(start->reasons, StateReasons::of(StateReason::NoKey));

    // Track and transmissions every 30 s on the move.
    r.fire(TimerType::Gnss);
    EXPECT_TRUE(r.journal.has("requestTrackPoint()"));
    r.fire(TimerType::IncidentTx);
    EXPECT_TRUE(r.timers.armed(TimerType::IncidentTx));

    // The thief stops: not short, a stopped incident with the ladder.
    r.motionStopped();
    r.expectPosition(State::Incident, Movement::Stopped);
    EXPECT_EQ(r.timers.deadline(TimerType::IncidentTx), r.clock.now);
}

// 19.5: the bike was moved a meter.
TEST(Scenario, MovedAMeter) {
    Rig r;
    r.toCheckMoving();
    r.advance(8);
    r.motionStopped();
    r.fire(TimerType::CheckLimit);
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.outbox.countOf(MessageType::IncidentStart), 1);
    EXPECT_EQ(r.outbox.countOf(MessageType::IncidentClosed), 1);
}

// 19.6: tamper on the parking, then STOLEN from the owner.
TEST(Scenario, TamperThenStolen) {
    Rig r;
    r.toGuard();
    r.journal.clear();
    const std::string incident = "#" + std::to_string(r.outbox.nextSeq);
    r.handle(Event::createTamperA());
    r.expectPosition(State::Incident, Movement::Stopped);
    EXPECT_TRUE(r.journal.inOrder({"cancelPositioning()", "persist(Incident/Stopped {TamperA} " + incident,
                                   "enqueue(IncidentStart " + incident + ")", "enqueue(Tamper " + incident + ")",
                                   "requestSession()"}))
        << r.journal.dump();

    r.command(EventType::CmdStolen);
    StateReasons both = StateReasons::of(StateReason::TamperA);
    both.add(StateReason::Stolen);
    EXPECT_EQ(r.sm.reasons(), both);
    // A key does not close it any more.
    r.motionStarted();
    EXPECT_FALSE(r.auth.isSearching());
}

// 19.7: a repeated command number is dropped by the command processor, before
// the machine; a reset between the snapshot and the ACK repeats the command.
TEST(Scenario, CommandRepeatAfterReset) {
    Rig r;
    r.toIncidentStopped();
    const CmdSeq seq = r.command(EventType::CmdStolen);
    r.reset();
    // The number survived in the snapshot: the processor sees a repeat.
    EXPECT_EQ(r.sm.lastCmdSeq(), seq);
}

// 19.8: the token fell out while riding; the owner picked it up.
TEST(Scenario, DroppedTokenPickedUp) {
    Rig r;
    r.toIncidentStopped1Min();
    r.motionStarted();
    r.expectPosition(State::Incident, Movement::Moving);
    ASSERT_TRUE(r.auth.isSearching());
    r.keyFound();
    r.expectPosition(State::Trip, Movement::Moving);
    EXPECT_FALSE(r.timers.armed(TimerType::Gnss));
    EXPECT_FALSE(r.timers.armed(TimerType::IncidentTx));
    EXPECT_TRUE(r.timers.armed(TimerType::TripRecheck));
    EXPECT_EQ(r.snapshots.stored->position->incidentId, 0u);
}

// 19.9 and HLD: gave the bike to a friend without the key.
TEST(Scenario, FriendWithoutKey) {
    Rig r;
    r.toIncidentMoving();
    const IncidentId first = r.sm.fields().incidentId;
    r.command(EventType::CmdCloseIncident);
    r.fire(TimerType::CheckLimit);
    EXPECT_EQ(r.sm.state(), State::Incident);
    EXPECT_GT(r.sm.fields().incidentId, first);
}

// HLD: the thief started while the owner sat in a cafe with the key in range.
TEST(Scenario, ThiefWhileOwnerInCafe) {
    Rig r;
    r.toTripMoving();                // The owner's key answered at the start.
    r.fire(TimerType::TripRecheck);  // 5 min later, on the move.
    r.expectPosition(State::Check, Movement::Moving);
    r.fire(TimerType::CheckLimit);   // The key is not with the bike any more.
    EXPECT_EQ(r.sm.state(), State::Incident);
    EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::NoKey));
    EXPECT_LT(r.outbox.last(MessageType::IncidentStart)->keySeenAgoS, 600u);  // "Key lost" hint.
}

// HLD: forgot the token, has the phone.
TEST(Scenario, PhoneAsKey) {
    Rig r;
    r.toCheckMoving();
    r.keyFound(KeyKind::Phone, 2);
    EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::Phone));
    EXPECT_EQ(r.count(Counter::ChecksByPhone), 1u);
}

// HLD: the owner arrived and left; parking point after parkingFixDelayMin.
TEST(Scenario, OwnerParks) {
    Rig r;
    r.toTripStopped();
    r.fire(TimerType::Autosleep);
    EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::TripEnded));
    r.fire(TimerType::ParkingFix);
    EXPECT_TRUE(r.journal.has("captureParkingPoint()"));
}

// HLD: an antenna broken off by accident, the owner rides with the token.
TEST(Scenario, AntennaBrokenOwnerRides) {
    Rig r;
    r.toGuard();
    r.handle(Event::createTamperB());
    r.motionStarted();
    r.keyFound();
    EXPECT_EQ(r.sm.state(), State::Trip);
    EXPECT_TRUE(r.journal.has("retireBrokenLoops()"));
}

// 19.10: discharge during an incident and recovery.
TEST(Scenario, DischargeAndRecovery) {
    Rig r;
    r.toIncidentStopped1Min();
    r.command(EventType::CmdStolen);
    r.handle(Event::createBatteryReserve());
    r.handle(Event::createMotionStarted());  // Frozen.
    r.expectPosition(State::Incident, Movement::Stopped1Min);
    r.handle(Event::createBatteryRecovered());
    r.expectPosition(State::Incident, Movement::Stopped1Min);
    EXPECT_TRUE(r.sm.reasons().has(StateReason::Stolen));
}

// HLD: a reboot loop at low charge.
TEST(Scenario, RebootLoopAtLowCharge) {
    Rig r;
    r.toGuard();
    for (int i = 0; i < 3; ++i) r.reset(ResetReason::Brownout);
    EXPECT_EQ(r.outbox.countOf(MessageType::Hello), 4);  // Bound + three resets.
    r.reset(ResetReason::Brownout, true);
    EXPECT_EQ(r.sm.powerMode(), PowerMode::Depleted);
    EXPECT_EQ(r.outbox.countOf(MessageType::Hello), 4);
}

// 19.11: firmware update fails.
TEST(Scenario, UpdateFails) {
    Rig r;
    r.toService();
    r.handle(Event::createOtaFinished(OtaOutcome::ServerRefused));
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.outbox.last(MessageType::OtaReport)->ota, OtaOutcome::ServerRefused);
    EXPECT_EQ(r.journal.calls.back(), "requestSession()");
}

// HLD: OTA during an incident is refused; the next STOLEN goes through.
TEST(Scenario, OtaInIncidentThenStolen) {
    Rig r;
    r.toIncidentStopped();
    const CmdSeq ota = r.command(EventType::CmdOta);
    EXPECT_TRUE(r.journal.has("nack(" + std::to_string(ota) + ",Busy)"));
    r.command(EventType::CmdStolen);
    EXPECT_TRUE(r.sm.reasons().has(StateReason::Stolen));
}

// 19.12: a reset in the middle of an incident, the bike still moving.
TEST(Scenario, ResetMidIncident) {
    Rig r;
    r.toIncidentMoving();
    r.reset(ResetReason::Brownout);
    r.expectPosition(State::Incident, Movement::Stopped);
    EXPECT_EQ(r.outbox.last(MessageType::Hello)->state, State::Incident);
    r.motionStarted();  // The sensor waits for a start: almost at once.
    r.expectPosition(State::Incident, Movement::Moving);
    EXPECT_TRUE(r.auth.isSearching());
}

// HLD: movement in a basement without network - the machine does not care;
// messages queue in the outbox.
TEST(Scenario, BasementWithoutNetwork) {
    Rig r;
    r.toCheckMoving();
    r.fire(TimerType::CheckLimit);
    for (int i = 0; i < 5; ++i) {
        r.fire(TimerType::Gnss);
        r.fire(TimerType::IncidentTx);
    }
    EXPECT_EQ(r.sm.state(), State::Incident);
    EXPECT_GE(r.outbox.sessions, 6);
}

// HLD: the BLE antenna is damaged - every ride is an incident; the owner
// closes on the move; Check again, a new incident.
TEST(Scenario, BleAntennaDamaged) {
    Rig r;
    r.toCheckMoving();
    r.unverifiable();
    EXPECT_EQ(r.sm.reasons(), StateReasons::of(StateReason::Unverifiable));
    const IncidentId first = r.sm.fields().incidentId;
    r.command(EventType::CmdCloseIncident);
    r.unverifiable();
    EXPECT_EQ(r.sm.state(), State::Incident);
    EXPECT_GT(r.sm.fields().incidentId, first);
}
