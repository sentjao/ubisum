// Basic types: Event, StateReasons, number counters, pairs.

#include "Rig.h"
#include "core/Event.h"
#include "core/Outbox.h"
#include "core/Snapshot.h"
#include "core/loop/StartFacts.h"
#include "core/Types.h"
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <type_traits>

using namespace ubisum;

TEST(Event, FactoriesCarryTheirData) {
    const Event a = Event::createMovementAllowed(5, KeyKind::Phone, 9);
    EXPECT_EQ(a.type(), EventType::MovementAllowed);
    EXPECT_EQ(a.auth().op, 5u);
    EXPECT_EQ(a.auth().kind, KeyKind::Phone);
    EXPECT_EQ(a.auth().keyId, 9u);
    EXPECT_EQ(a.authOp(), 5u);

    EXPECT_EQ(Event::createMovementUnverifiable(6).authOp(), 6u);
    EXPECT_EQ(Event::createTimer(TimerType::Still).timer().type, TimerType::Still);
    EXPECT_EQ(Event::createCommand(EventType::CmdPing, 77).cmdSeq(), 77u);
    EXPECT_EQ(Event::createOtaFinished(OtaOutcome::NoProgress).ota(), OtaOutcome::NoProgress);
}

TEST(Event, EqualityComparesTypeAndActiveData) {
    EXPECT_EQ(Event::createTimer(TimerType::Gnss), Event::createTimer(TimerType::Gnss));
    EXPECT_FALSE(Event::createTimer(TimerType::Gnss) == Event::createTimer(TimerType::IncidentTx));
    EXPECT_FALSE(Event::createTamperA() == Event::createTamperB());
    EXPECT_FALSE(Event::createCommand(EventType::CmdPing, 1) == Event::createCommand(EventType::CmdOta, 1));
    EXPECT_EQ(Event::createMovementAllowed(1, KeyKind::Token, 2), Event::createMovementAllowed(1, KeyKind::Token, 2));
    EXPECT_FALSE(Event::createMovementAllowed(1, KeyKind::Token, 2) ==
                 Event::createMovementAllowed(1, KeyKind::Phone, 2));
}

TEST(Event, IsSmallValueType) {
    EXPECT_LE(sizeof(Event), 16u);
    EXPECT_TRUE(std::is_trivially_copyable_v<Event>);
}

TEST(StateReasons, NoKeyClass) {
    EXPECT_FALSE(StateReasons{}.allNoKeyClass());
    EXPECT_TRUE(StateReasons::of(StateReason::NoKey).allNoKeyClass());

    StateReasons r = StateReasons::of(StateReason::NoKey);
    r.add(StateReason::Unverifiable);
    EXPECT_TRUE(r.allNoKeyClass());
    r.add(StateReason::TamperA);
    EXPECT_FALSE(r.allNoKeyClass());

    EXPECT_FALSE(StateReasons::of(StateReason::Stolen).allNoKeyClass());
}

TEST(StateReasons, ValidForState) {
    EXPECT_TRUE(StateReasons::of(StateReason::Motion).isValidFor(State::Check));
    EXPECT_FALSE(StateReasons::of(StateReason::Motion).isValidFor(State::Guard));
    EXPECT_TRUE(StateReasons::of(StateReason::ClosedByOwner).isValidFor(State::Guard));
    EXPECT_TRUE(StateReasons::of(StateReason::ClosedByOwner).isValidFor(State::Check));

    StateReasons two = StateReasons::of(StateReason::NoKey);
    two.add(StateReason::Stolen);
    EXPECT_TRUE(two.isValidFor(State::Incident));

    StateReasons twoGuard = StateReasons::of(StateReason::Boot);
    twoGuard.add(StateReason::Bound);
    EXPECT_FALSE(twoGuard.isValidFor(State::Guard));  // Only Incident collects reasons.
}

TEST(Types, ValidPairs) {
    EXPECT_TRUE(isValidPair(State::Guard, Movement::Stopped));
    EXPECT_FALSE(isValidPair(State::Guard, Movement::Moving));
    EXPECT_TRUE(isValidPair(State::Check, Movement::Stopped));
    EXPECT_FALSE(isValidPair(State::Trip, Movement::Stopped1Min));
    EXPECT_TRUE(isValidPair(State::Incident, Movement::Stopped1Min));
}

// Part II, 16.1: a number counter skips 0 on wrap-around.
TEST(Numbers, CounterSkipsZeroOnWrap) {
    uint32_t counter = UINT32_MAX;
    EXPECT_EQ(nextId(counter), 1u);
    EXPECT_EQ(nextId(counter), 2u);
}

TEST(Numbers, IncidentIdWrapsToOne) {
    Rig r;
    MachineSnapshot s;
    s.state = State::Guard;
    s.reasons = StateReasons::of(StateReason::Boot);
    s.primaryReason = StateReason::Boot;
    s.lastIncidentId = UINT32_MAX;
    r.snapshots.stored = s;
    r.reset(ResetReason::PowerOn);
    r.handle(Event::createTamperA());
    EXPECT_EQ(r.sm.fields().incidentId, 1u);
}

TEST(Event, ExternalPowerEventsCarryNoData) {
    EXPECT_EQ(Event::createExternalPowerConnected().type(), EventType::ExternalPowerConnected);
    EXPECT_EQ(Event::createExternalPowerDisconnected().type(), EventType::ExternalPowerDisconnected);
    EXPECT_FALSE(Event::createExternalPowerConnected().isCommand());
    EXPECT_EQ(Event::createExternalPowerConnected(), Event::createExternalPowerConnected());
    EXPECT_FALSE(Event::createExternalPowerConnected() == Event::createExternalPowerDisconnected());
}

// Finding N2: the machine and the loop read the same start facts -- one
// StartKind and one ResetReason, so a value means the same on both sides.
TEST(Types, MachineAndLoopShareTheStartTypes) {
    static_assert(std::is_same_v<decltype(StartInfo::kind), decltype(StartFacts::kind)>);
    static_assert(std::is_same_v<decltype(StartInfo::resetReason), decltype(StartFacts::resetReason)>);
    static_assert(std::is_same_v<decltype(OutboxItem::resetReason), decltype(StartFacts::resetReason)>);
    SUCCEED();
}

TEST(Names, EveryResetAndHelloReasonHasItsOwnName) {
    std::set<std::string> resets;
    for (uint8_t v = 0; v <= static_cast<uint8_t>(ResetReason::Other); ++v)
    {
        resets.insert(resetReasonName(static_cast<ResetReason>(v)));
    }
    EXPECT_EQ(resets.size(), static_cast<size_t>(ResetReason::Other) + 1);
    EXPECT_EQ(resets.count("?"), 0u);

    std::set<std::string> hellos;
    for (uint8_t v = 0; v <= static_cast<uint8_t>(HelloReason::Recovered); ++v)
    {
        hellos.insert(helloReasonName(static_cast<HelloReason>(v)));
    }
    EXPECT_EQ(hellos.size(), static_cast<size_t>(HelloReason::Recovered) + 1);
    EXPECT_EQ(hellos.count("?"), 0u);
}
