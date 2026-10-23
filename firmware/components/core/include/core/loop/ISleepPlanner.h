#pragma once
#include "core/Interface.h"
#include "core/loop/SleepPlan.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// A sleep planner: decides, never acts (decision F4, G13). The loop holds two
// -- ForcedSleepPlanner and RegularSleepPlanner -- and asks each in turn.
//
//   plan(now)             -- a plan if the device should sleep now, else empty.
//   nextCheckTimeout(now) -- the nearest absolute monotonic time the loop must
//                            wake to re-check if no event arrives, else empty
//                            (no deadline). The loop waits for the earliest of
//                            the two planners' timeouts (decision G4).
class ISleepPlanner : Interface {
public:
    virtual ~ISleepPlanner() = default;
    virtual std::optional<SleepPlan> plan(uint64_t nowUs) = 0;
    virtual std::optional<uint64_t>  nextCheckTimeout(uint64_t nowUs) = 0;
};

} // namespace ubisum
