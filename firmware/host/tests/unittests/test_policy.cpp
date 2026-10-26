#include "core/loop/GuardLimits.h"
#include "core/loop/SleepPolicy.h"
#include "core/loop/LoopConfig.h"
#include <gtest/gtest.h>

using namespace ubisum;

namespace { constexpr uint64_t kSvc = minutesToUs(15); }

TEST(GuardLimits, GuardIsSleeping) {
    auto g = guardLimitsFor(State::Guard, Movement::Stopped, PowerMode::Normal, false, kSvc);
    ASSERT_TRUE(g.maxIdleUs.has_value());
    EXPECT_EQ(*g.maxIdleUs, kMaxIdleUs);
    EXPECT_EQ(*g.maxAwakeInPositionUs, kMaxAwakeInPositionUs);
    EXPECT_FALSE(g.maxStateDurationUs.has_value());
}

TEST(GuardLimits, CheckHasStateDurationOnly) {
    auto g = guardLimitsFor(State::Check, Movement::Moving, PowerMode::Normal, false, kSvc);
    EXPECT_FALSE(g.maxIdleUs.has_value());
    EXPECT_FALSE(g.maxAwakeInPositionUs.has_value());
    ASSERT_TRUE(g.maxStateDurationUs.has_value());
    EXPECT_EQ(*g.maxStateDurationUs, kCheckStateDurationUs);
}

TEST(GuardLimits, DepletedOverridesState) {
    auto g = guardLimitsFor(State::Trip, Movement::Moving, PowerMode::Depleted, false, kSvc);
    EXPECT_TRUE(g.maxIdleUs.has_value());  // sleeping limits regardless of Trip
}

TEST(GuardLimits, SetupSplitByExternalPower) {
    auto on  = guardLimitsFor(State::Setup, Movement::Stopped, PowerMode::Normal, true, kSvc);
    EXPECT_FALSE(on.maxIdleUs.has_value());           // plugged: no ceiling (G5)
    EXPECT_FALSE(on.maxAwakeInPositionUs.has_value());
    auto off = guardLimitsFor(State::Setup, Movement::Stopped, PowerMode::Normal, false, kSvc);
    EXPECT_TRUE(off.maxIdleUs.has_value());            // off power: guarded
}

TEST(GuardLimits, ServiceUsesConfiguredCeiling) {
    auto g = guardLimitsFor(State::Service, Movement::Stopped, PowerMode::Normal, false, kSvc);
    ASSERT_TRUE(g.maxStateDurationUs.has_value());
    EXPECT_EQ(*g.maxStateDurationUs, kSvc);
}

// Consistency invariant (spec section 11.2): any position with a state-duration
// limit must forbid deep sleep, or the RAM count would reset every wake.
TEST(Consistency, StateDurationImpliesNoDeepSleep) {
    const State states[] = {State::Setup, State::Guard, State::Check,
                            State::Trip, State::Incident, State::Service};
    const Movement moves[] = {Movement::Stopped, Movement::Moving, Movement::Stopped1Min};
    for (State s : states)
        for (Movement m : moves)
            for (bool ext : {false, true}) {
                auto g = guardLimitsFor(s, m, PowerMode::Normal, ext, kSvc);
                if (g.maxStateDurationUs.has_value()) {
                    EXPECT_FALSE(deepSleepAllowed(s, m, PowerMode::Normal, ext))
                        << "state=" << static_cast<int>(s);
                }
            }
}

TEST(SleepPolicy, Table) {
    EXPECT_TRUE(deepSleepAllowed(State::Guard, Movement::Stopped, PowerMode::Normal, false));
    EXPECT_FALSE(deepSleepAllowed(State::Check, Movement::Moving, PowerMode::Normal, false));
    EXPECT_FALSE(deepSleepAllowed(State::Trip, Movement::Moving, PowerMode::Normal, false));
    EXPECT_TRUE(deepSleepAllowed(State::Incident, Movement::Stopped1Min, PowerMode::Normal, false));
    EXPECT_FALSE(deepSleepAllowed(State::Incident, Movement::Moving, PowerMode::Normal, false));
    EXPECT_FALSE(deepSleepAllowed(State::Setup, Movement::Stopped, PowerMode::Normal, true));
    EXPECT_TRUE(deepSleepAllowed(State::Setup, Movement::Stopped, PowerMode::Normal, false));
    EXPECT_TRUE(deepSleepAllowed(State::Trip, Movement::Moving, PowerMode::Depleted, false));
}

// The idle limit must sit comfortably above the minimum-sleep floor, so an
// honest short wait (milliseconds between an event and the next operation, plus
// a wait no closer than kMinSleepUs) never trips it (spec 12.3, decision F6).
// This is the part of A5 that is a real invariant today.
//
// The other half -- "maxAwakeInPositionUs >= the longest honest operation chain
// (ModemFirstAttach + Session + XtraDownload + ParkingFix)" -- cannot be
// asserted until those per-operation business limits are measured on the board
// (spec 12.2, "замерить"); comparing against maxAwakeServiceUs was not that
// invariant (review-2 K14). Left as documented debt, not a misleading check.
TEST(Consistency, IdleLimitSitsAboveTheSleepFloor) {
    EXPECT_GT(kMaxIdleUs, kMinSleepUs);
    EXPECT_GE(kMaxIdleUs, kMinSleepUs * 10);
}
