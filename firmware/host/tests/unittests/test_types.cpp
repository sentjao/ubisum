// Basic types: Event, StateReasons, number counters, pairs.

#include "Rig.h"
#include "core/Event.h"
#include "core/Outbox.h"
#include "core/Snapshot.h"
#include "core/loop/StartFacts.h"
#include "core/Types.h"
#include "core/ICommandReply.h"
#include "core/ResetReason.h"
#include "core/loop/FaultKind.h"
#include "core/loop/OperationKind.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <map>
#include <set>
#include <vector>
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
    EXPECT_EQ(Event::createCommand(EventType::CmdSetConfig, 77).cmdSeq(), 77u);
    EXPECT_EQ(Event::createOtaFinished(OtaOutcome::NoProgress).ota(), OtaOutcome::NoProgress);
}

TEST(Event, EqualityComparesTypeAndActiveData) {
    EXPECT_EQ(Event::createTimer(TimerType::Gnss), Event::createTimer(TimerType::Gnss));
    EXPECT_FALSE(Event::createTimer(TimerType::Gnss) == Event::createTimer(TimerType::IncidentTx));
    EXPECT_FALSE(Event::createTamperA() == Event::createTamperB());
    EXPECT_FALSE(Event::createCommand(EventType::CmdSetConfig, 1) == Event::createCommand(EventType::CmdOta, 1));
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

// The machine and the loop read the same start facts -- one StartKind and one
// ResetReason, so a value means the same on both sides.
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
    for (uint8_t v = 0; v <= static_cast<uint8_t>(HelloReason::SafeMode); ++v)
    {
        hellos.insert(helloReasonName(static_cast<HelloReason>(v)));
    }
    EXPECT_EQ(hellos.size(), static_cast<size_t>(HelloReason::SafeMode) + 1);
    EXPECT_EQ(hellos.count("?"), 0u);
}

namespace {

// Distinct names and no "?" for the values 0 ... last: every value has its own.
template <typename E, typename F>
void expectOwnNames(E last, F name)
{
    std::set<std::string> names;
    for (unsigned v = 0; v <= static_cast<unsigned>(last); ++v)
    {
        names.insert(name(static_cast<E>(v)));
    }
    EXPECT_EQ(names.size(), static_cast<size_t>(last) + 1);
    EXPECT_EQ(names.count("?"), 0u);
}

} // namespace

TEST(Names, EveryCommandAndFaultValueHasItsOwnName) {
    expectOwnNames(NackReason::Stolen, nackReasonName);
    expectOwnNames(InvalidReason::Undecodable, invalidReasonName);
    expectOwnNames(StateReason::Unrestored, reasonName);
    expectOwnNames(FaultKind::SnapshotNotWritten, faultName);
    expectOwnNames(ContractViolationKind::BeginWhileBusy, contractViolationName);
    expectOwnNames(StateMachineErrorKind::TransitionToSameState, stateMachineErrorName);
    expectOwnNames(SnapshotField::LastCmdSeq, snapshotFieldName);
    expectOwnNames(OperationKind::PmuRead, operationName);
}

// New values went to the end, in the order the wire enumerations mirror.
TEST(Types, NewValuesKeepTheirPlaces) {
    EXPECT_EQ(static_cast<int>(StateReason::Unrestored), 18);
    EXPECT_EQ(static_cast<int>(NackReason::UnknownCommand), 4);
    EXPECT_EQ(static_cast<int>(NackReason::InvalidCommand), 5);
    EXPECT_EQ(static_cast<int>(NackReason::Stolen), 6);
    EXPECT_EQ(static_cast<int>(HelloReason::SafeMode), 3);
    EXPECT_EQ(static_cast<int>(DepletedCause::Unrestored), 3);
    EXPECT_EQ(static_cast<int>(ContractViolationKind::CommandInDepleted), 4);
    EXPECT_EQ(static_cast<int>(ContractViolationKind::BeginWhileBusy), 5);
    EXPECT_EQ(static_cast<int>(FaultKind::StateMachineError), 11);
    EXPECT_EQ(static_cast<int>(FaultKind::SnapshotLost), 12);
    EXPECT_EQ(static_cast<int>(FaultKind::SnapshotPartial), 13);
    EXPECT_EQ(static_cast<int>(FaultKind::SnapshotNotWritten), 14);
    EXPECT_EQ(kSnapshotFieldCount, 10u);
    EXPECT_EQ(kOperationKindCount, 16u);
    EXPECT_EQ(static_cast<int>(OperationKind::ModemRecovery), 11);
}

// Only a lost snapshot makes the report urgent; a snapshot read in part or
// not written is logged by the server.
TEST(Types, OnlyALostSnapshotDegradesProtection) {
    EXPECT_TRUE(isProtectionDegrading(FaultKind::SnapshotLost));
    EXPECT_FALSE(isProtectionDegrading(FaultKind::SnapshotPartial));
    EXPECT_FALSE(isProtectionDegrading(FaultKind::SnapshotNotWritten));
    EXPECT_FALSE(isProtectionDegrading(FaultKind::StateMachineError));
}

// The boot epoch grows on a chip reset and never on a wake from deep sleep,
// ordinary or forced.
TEST(Types, ChipResetIsEveryReasonButTheTwoWakes) {
    const std::map<ResetReason, bool> expected = {
        {ResetReason::PowerOn, true},      {ResetReason::DeepSleepWake, false},
        {ResetReason::Panic, true},        {ResetReason::Watchdog, true},
        {ResetReason::Software, true},     {ResetReason::OtaReboot, true},
        {ResetReason::ForcedSleep, false}, {ResetReason::Brownout, true},
        {ResetReason::Other, true},
    };
    ASSERT_EQ(expected.size(), static_cast<size_t>(ResetReason::Other) + 1);
    for (const auto& [reason, chipReset] : expected)
    {
        EXPECT_EQ(isChipReset(reason), chipReset) << resetReasonName(reason);
    }
}

// The table of allowed (state, reason) pairs, written out by hand from the
// spec's list and compared with the one table the code has.
TEST(Types, AllowedReasonsMatchTheHandWrittenTable) {
    using R = StateReason;
    const std::map<State, std::vector<R>> allowed = {
        {State::Setup,    {R::Unbound, R::Unrestored}},
        {State::Guard,    {R::Bound, R::Boot, R::TripEnded, R::ShortMovement, R::ClosedByOwner, R::OtaFailed,
                           R::Charged, R::Unrestored}},
        {State::Check,    {R::ClosedByOwner, R::Motion, R::TripRecheck, R::Unrestored}},
        {State::Trip,     {R::Token, R::Phone, R::Unrestored}},
        {State::Incident, {R::NoKey, R::Unverifiable, R::TamperA, R::TamperB, R::Stolen, R::Unrestored}},
        {State::Service,  {R::OtaCommand, R::Unrestored}},
    };
    ASSERT_EQ(allowed.size(), static_cast<size_t>(State::Service) + 1);
    for (const auto& [state, reasons] : allowed)
    {
        for (size_t i = 0; i < kStateReasonCount; ++i)
        {
            const auto r = static_cast<StateReason>(i);
            const bool expected = std::find(reasons.begin(), reasons.end(), r) != reasons.end();
            EXPECT_EQ(isAllowed(state, r), expected) << stateName(state) << " " << reasonName(r);
        }
    }
}

// Unrestored is a class of its own: not "no key", so a short movement does
// not close such an incident; alone it is a valid reason set in any state.
TEST(Types, UnrestoredIsAClassOfItsOwn) {
    EXPECT_EQ(reasonClass(StateReason::Unrestored), ReasonClass::Unknown);
    EXPECT_FALSE(StateReasons::of(StateReason::Unrestored).allNoKeyClass());

    StateReasons mixed = StateReasons::of(StateReason::NoKey);
    mixed.add(StateReason::Unrestored);
    EXPECT_FALSE(mixed.allNoKeyClass());
    EXPECT_TRUE(mixed.isValidFor(State::Incident));

    for (const State s : {State::Setup, State::Guard, State::Check, State::Trip, State::Incident, State::Service})
    {
        EXPECT_TRUE(StateReasons::of(StateReason::Unrestored).isValidFor(s)) << stateName(s);
    }
    StateReasons twoInGuard = StateReasons::of(StateReason::Boot);
    twoInGuard.add(StateReason::Unrestored);
    EXPECT_FALSE(twoInGuard.isValidFor(State::Guard)) << "only Incident collects reasons";
}

// A state value outside the enumeration takes no reason, not even Unrestored.
TEST(Types, AnUnknownStateTakesNoReason) {
    const auto unknown = static_cast<State>(0xff);
    EXPECT_FALSE(isAllowed(unknown, StateReason::Unrestored));
    EXPECT_FALSE(StateReasons::of(StateReason::Unrestored).isValidFor(unknown));
}
