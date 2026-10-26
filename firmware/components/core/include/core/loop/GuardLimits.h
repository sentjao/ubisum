#pragma once
#include "core/Types.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// The three awake limits for a position (decision F1, F6). An empty limit is
// not guarded. The source of truth is guardLimitsFor(); the ForcedSleepPlanner
// counts time against these in RAM, every count from the moment these limits
// began to apply in this wake-up: the entry into the position (A5b finding N1)
// or a change of the limits themselves within it -- Setup taken off external
// power (A2b review, R5-1).
//
// Two of them bound one wake-up in a position that sleeps; the third bounds a
// position that never sleeps (the consistency test holds them apart).
struct GuardLimits {
    std::optional<uint64_t> maxIdleUs;             // Awake here with nothing busy.
    std::optional<uint64_t> maxAwakeInPositionUs;  // Awake here, busy or not, in one wake-up.
    std::optional<uint64_t> maxStateDurationUs;    // Time here, in a position that never sleeps.

    friend bool operator==(const GuardLimits&, const GuardLimits&) = default;
};

// Limits as a pure function of the machine's axes plus whether external power
// is present (decision F1, F6, G5). The axes are passed directly rather than a
// Position so the loop does not depend on the whole StateMachine header; the
// function uses only the axes, never the reason set.
//
// maxAwakeServiceUs is MachineConfig's Service ceiling, passed in because it is
// business-tunable.
GuardLimits guardLimitsFor(State state, Movement movement, PowerMode power,
                           bool externalPower, uint64_t maxAwakeServiceUs);

} // namespace ubisum
