#pragma once
#include <cstdint>

namespace ubisum {

// Unit conversion. Inside the machine all time is uint64_t microseconds
// (open question 9); configuration in seconds and minutes is converted once,
// when it is read.
constexpr uint64_t secondsToUs(uint64_t s) { return s * 1'000'000ULL; }
constexpr uint64_t minutesToUs(uint64_t m) { return secondsToUs(m * 60ULL); }

// Parameters of the machine (HLD section 20). Defaults are the HLD values.
struct MachineConfig {
    uint64_t keyCheckLimitUs      = secondsToUs(30);  // keyCheckLimitS
    uint64_t consistentMovementUs = secondsToUs(20);  // consistentMovementS
    uint64_t tripRecheckUs        = minutesToUs(5);   // tripRecheckMin
    uint64_t autoSleepDelayUs     = secondsToUs(60);  // autoSleepDelayS
    uint64_t parkingFixDelayUs    = minutesToUs(10);  // parkingFixDelayMin
    // maxAwakeMs(Service). TODO(bench): measure; placeholder.
    uint64_t maxAwakeServiceUs    = minutesToUs(15);
};

// The Still timer: an incident stopped for a minute (spec 5.2, section 6).
inline constexpr uint64_t kStillUs = minutesToUs(1);

} // namespace ubisum
