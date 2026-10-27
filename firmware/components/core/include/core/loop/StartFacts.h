#pragma once
#include "core/ResetReason.h"
#include <cstdint>

namespace ubisum {

// Which hardware signalled the wake-up (a mask: several at once are possible).
enum class WakeCause : uint32_t {
    Timer   = 1u << 0,
    Motion  = 1u << 1,
    TamperA = 1u << 2,
    TamperB = 1u << 3,
    Pmu     = 1u << 4,
};

// What IStartInfo reports, read once at the top of app_main.
struct StartFacts {
    StartKind   kind            = StartKind::ColdOrReset;
    ResetReason resetReason     = ResetReason::PowerOn;
    uint32_t    wake            = 0;      // Mask of WakeCause.
    // A forced-sleep mark is valid only after a deep-sleep wake; on a panic or
    // watchdog it is stale and must be ignored (decision G1).
    bool        forcedSleepMark = false;
    bool        imagePendingVerify = false;  // For OtaReboot detection (F11).
};

} // namespace ubisum
