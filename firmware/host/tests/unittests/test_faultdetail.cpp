// The AwakeLimit detail: cause + position as a mixed-radix index (event loop
// spec 12.6, 15; decision I8).
#include "core/loop/FaultDetail.h"
#include <gtest/gtest.h>
#include <set>

using namespace ubisum;

TEST(FaultDetail, RoundTripAll108) {
    const ForcedCause causes[] = {ForcedCause::IdleLimit, ForcedCause::AwakeInPositionLimit,
                                  ForcedCause::StateDurationLimit};
    std::set<uint16_t> seen;
    for (ForcedCause c : causes)
        for (uint16_t s = 0; s < kStates; ++s)
            for (uint16_t m = 0; m < kMovements; ++m)
                for (uint16_t p = 0; p < kPowerModes; ++p) {
                    const uint16_t d = awakeLimitDetail(c, static_cast<State>(s), static_cast<Movement>(m),
                                                        static_cast<PowerMode>(p));
                    EXPECT_LT(d, kAwakeLimitDetails);
                    seen.insert(d);
                    const auto r = decodeAwakeLimitDetail(d);
                    EXPECT_EQ(r.cause, awakeCauseIndex(c));
                    EXPECT_EQ(r.state, static_cast<State>(s));
                    EXPECT_EQ(r.movement, static_cast<Movement>(m));
                    EXPECT_EQ(r.power, static_cast<PowerMode>(p));
                }
    EXPECT_EQ(seen.size(), 108u);   // every combination distinct
}

// The spec's worked example: Check, moving, normal power, state duration -> 26.
TEST(FaultDetail, SpecExample) {
    EXPECT_EQ(awakeLimitDetail(ForcedCause::StateDurationLimit, State::Check, Movement::Moving,
                               PowerMode::Normal), 26);
}
