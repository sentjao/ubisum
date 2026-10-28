#pragma once
#include "core/Config.h"
#include <cstdint>

// The core relies on assert() in every build, the firmware included: a fired
// assert is a reboot with a breadcrumb, part of the protection (spec 12.7). A
// build with NDEBUG would drop it silently, so it does not compile (P9).
#if defined(NDEBUG)
#error "Ubisum core needs assert() in every build (spec 12.7): do not define NDEBUG"
#endif

namespace ubisum {

// Time elapsed from `since` to `now`, never negative. Moments are unsigned: a
// `since` read later than `now` would wrap to ~584 000 years (P1). All moments
// that are compared are read in one order by design; this is the insurance.
inline constexpr uint64_t elapsedUs(uint64_t nowUs, uint64_t sinceUs)
{
    return nowUs > sinceUs ? nowUs - sinceUs : 0;
}

// Constants of the event loop and planner. Business-tunable values stay in
// MachineConfig / SET_CONFIG; these are code constants (HLD section 20), each
// chosen by a decision of the event-loop spec (draft 6.1).

// Deep sleep costs a full boot on wake-up; for a wake-up closer than this,
// waiting awake is cheaper (decision F2, G4). Refine against measurement P6.
inline constexpr uint64_t kMinSleepUs = secondsToUs(1);

// A timer entry counts as expired a little before its deadline, to absorb the
// rounding between the loop's tick-based wait and the RTC clock (decision F8, H3).
inline constexpr uint64_t kExpiryToleranceUs = 50'000;  // 50 ms

// Awake limits per position (decision F1, F6). Idle: awake with nothing busy.
// Awake-in-position: the ceiling for one stay in a position within a wake-up,
// busy or not (A5b finding N1; renamed after the A2b review). The idle limit is
// well above an honest gap (milliseconds between an event and the next
// operation, plus a wait no closer than kMinSleepUs).
inline constexpr uint64_t kMaxIdleUs            = secondsToUs(20);
inline constexpr uint64_t kMaxAwakeInPositionUs = minutesToUs(30);
inline constexpr uint64_t kCheckStateDurationUs = secondsToUs(60);  // Check (F1).

// The ceiling of one stay in Service: the longest honest firmware update. A
// code constant like the others, not a setting: a ceiling the server could
// change in the middle of an update would restart the count (the limits that
// apply changed) and quietly extend it. The update command's own limit must
// be below it, or the machine refuses the command. TODO(bench): measure; this
// value is a placeholder.
inline constexpr uint64_t kMaxAwakeServiceUs = minutesToUs(15);

// After a service operation overruns its guard the loop asks it to recover;
// if it is still busy this much later, forced sleep (decision F15).
inline constexpr uint64_t kOperationGraceUs = secondsToUs(5);

// An owner that was told its entry expired and stays FREE this long without
// taking it has a bug: StaleTimerEntry, the entry is dropped (decision J3, L1).
// The normal path "notice -> order -> runOperation -> consume" takes
// milliseconds.
inline constexpr uint64_t kStaleEntryUs = secondsToUs(10);

// A task waiting at the closed sleep gate wakes this often to re-check it; it
// leaves only through an open gate (decision L7). Finite, as every wait (spec 5).
inline constexpr uint64_t kGateWaitSliceUs = secondsToUs(1);

// Forced-sleep backoff ladder: 1, 2, 5, 15 min, 1 h, 4 h, then 4 h (F4, 12.3).
inline constexpr uint64_t kForcedBackoffUs[] = {
    minutesToUs(1), minutesToUs(2), minutesToUs(5), minutesToUs(15),
    minutesToUs(60), minutesToUs(240),
};
inline constexpr uint8_t kForcedBackoffCount =
    static_cast<uint8_t>(sizeof(kForcedBackoffUs) / sizeof(kForcedBackoffUs[0]));

inline uint64_t forcedBackoffUs(uint8_t step) {
    return kForcedBackoffUs[step < kForcedBackoffCount ? step : kForcedBackoffCount - 1];
}

} // namespace ubisum
