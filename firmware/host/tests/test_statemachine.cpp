#include <gtest/gtest.h>
#include "core/StateMachine.h"
#include "FakeClock.h"
#include "FakeLog.h"

using namespace ubisum;

namespace {

// A state machine wired to fake services. Members are constructed in
// declaration order, so clock and log exist before sm uses them.
struct Fixture {
    FakeClock    clock;
    FakeLog      log;
    StateMachine sm{clock, log};

    void toGuard() { sm.handle(Event::bindingComplete()); }
    void toCheck() { toGuard(); sm.handle(Event::motionStarted()); }
    void toTrip()  { toCheck(); sm.handle(Event::movementAllowed()); }
};

} // namespace

// --- Event value type ---

TEST(Event, TimerCarriesItsId) {
    EXPECT_EQ(Event::timer(TimerId::Autosleep).timer(), TimerId::Autosleep);
}

TEST(Event, NonTimerReportsNoTimer) {
    EXPECT_EQ(Event::motionStarted().timer(), TimerId::None);
}

TEST(Event, EqualityComparesTypeAndPayload) {
    EXPECT_EQ(Event::timer(TimerId::Gnss), Event::timer(TimerId::Gnss));
    EXPECT_NE(Event::timer(TimerId::Gnss), Event::timer(TimerId::Heartbeat));
    EXPECT_NE(Event::tamperA(), Event::tamperB());
}

// --- Single matrix cells (HLD section 5.3) ---

TEST(StateMachine, StartsInSetup) {
    Fixture f;
    EXPECT_EQ(f.sm.state(), State::Setup);
}

TEST(StateMachine, BindingMovesSetupToGuard) {
    Fixture f;
    f.toGuard();
    EXPECT_EQ(f.sm.state(), State::Guard);
}

TEST(StateMachine, MotionInGuardGoesToCheck) {
    Fixture f;
    f.toCheck();
    EXPECT_EQ(f.sm.state(), State::Check);
}

TEST(StateMachine, MovementAllowedGoesToTrip) {
    Fixture f;
    f.toTrip();
    EXPECT_EQ(f.sm.state(), State::Trip);
}

TEST(StateMachine, MovementDeniedGoesToIncident) {
    Fixture f;
    f.toCheck();
    f.sm.handle(Event::movementDenied());
    EXPECT_EQ(f.sm.state(), State::Incident);
}

TEST(StateMachine, UnverifiableIsTreatedAsDenied) {
    Fixture f;
    f.toCheck();
    f.sm.handle(Event::movementUnverifiable());
    EXPECT_EQ(f.sm.state(), State::Incident);
}

TEST(StateMachine, MotionStoppedDuringCheckReturnsToGuard) {
    Fixture f;
    f.toCheck();
    f.sm.handle(Event::motionStopped());
    EXPECT_EQ(f.sm.state(), State::Guard);
}

TEST(StateMachine, LateAuthorizationAnswerAfterAbortedCheckIsIgnored) {
    Fixture f;
    f.toCheck();
    f.sm.handle(Event::motionStopped());
    f.sm.handle(Event::movementDenied());  // answer to the abandoned request
    EXPECT_EQ(f.sm.state(), State::Guard);
}

TEST(StateMachine, PresenceLostDuringTripRechecks) {
    Fixture f;
    f.toTrip();
    f.sm.handle(Event::presenceLost());
    EXPECT_EQ(f.sm.state(), State::Check);
}

// --- Rules that apply from any state ---

TEST(StateMachine, TamperFromGuardGoesToIncident) {
    Fixture f;
    f.toGuard();
    f.sm.handle(Event::tamperA());
    EXPECT_EQ(f.sm.state(), State::Incident);
}

TEST(StateMachine, TamperInSetupIsIgnored) {
    Fixture f;
    f.sm.handle(Event::tamperA());
    EXPECT_EQ(f.sm.state(), State::Setup);  // loops are still being installed
}

TEST(StateMachine, BatteryReserveGoesToBatteryDepleted) {
    Fixture f;
    f.toTrip();
    f.sm.handle(Event::batteryReserve());
    EXPECT_EQ(f.sm.state(), State::BatteryDepleted);
}

TEST(StateMachine, TamperInBatteryDepletedIsIgnored) {
    Fixture f;
    f.toGuard();
    f.sm.handle(Event::batteryReserve());
    f.sm.handle(Event::tamperB());
    EXPECT_EQ(f.sm.state(), State::BatteryDepleted);  // nothing happens there
}

// --- Scenarios (HLD section 21.2) ---

TEST(Scenario, OwnerWalksUpWithTokenAndRidesAway) {
    Fixture f;
    f.sm.handle(Event::bindingComplete());
    EXPECT_EQ(f.sm.state(), State::Guard);

    f.sm.handle(Event::motionStarted());
    EXPECT_EQ(f.sm.state(), State::Check);

    f.sm.handle(Event::movementAllowed());
    EXPECT_EQ(f.sm.state(), State::Trip);

    // Parked longer than autoSleepDelay: back to Guard, no alarm, no radio.
    f.sm.handle(Event::timer(TimerId::Autosleep));
    EXPECT_EQ(f.sm.state(), State::Guard);
}

TEST(Scenario, OwnerLeftAndThiefRodeAway) {
    Fixture f;
    f.toTrip();  // owner's token is still nearby

    f.sm.handle(Event::presenceLost());  // token gone while moving
    EXPECT_EQ(f.sm.state(), State::Check);

    f.sm.handle(Event::movementUnverifiable());  // no token, no phone, no answer
    EXPECT_EQ(f.sm.state(), State::Incident);
}

TEST(Scenario, BikeMovedAMeterWithoutToken) {
    Fixture f;
    f.toCheck();
    f.sm.handle(Event::motionStopped());  // stopped before the decision
    EXPECT_EQ(f.sm.state(), State::Guard);
}
