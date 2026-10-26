#pragma once
#include <cstdint>

namespace ubisum {

// How this run of app_main began (decision F4, F11).
enum class StartKind : uint8_t {
    ColdOrReset,   // Power-on, panic, watchdog, software reset, forced-sleep wake.
    DeepSleepWake, // Ordinary timer/sensor wake from a regular deep sleep.
};

// Why the chip reset or woke. New values go to the end only.
enum class ResetReason : uint8_t {
    PowerOn,
    DeepSleepWake,
    Panic,
    Watchdog,
    Software,     // Our own intentional restart.
    OtaReboot,    // Rebooted into a new image awaiting verification (F11).
    ForcedSleep,  // Woke from a forced sleep (F4).
    Brownout,
    Other,
    // Keep faultName-style helpers out: ResetReason has no exhaustive switch
    // that must stay complete, and the server treats unknown values as Other.
};

// A reset that a hang caused: the breadcrumb then says where (decision G7).
constexpr bool isHangReset(ResetReason r) {
    return r == ResetReason::Watchdog || r == ResetReason::Panic;
}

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
