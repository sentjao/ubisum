#pragma once
#include <cstdint>

namespace ubisum {

// How and why the chip started: one definition for the machine and the loop,
// so a value means the same on both sides. The platform reports the chip's
// facts; the core turns them into these values and never reads the hardware.

// The two paths of app_main (spec 5.2, section 8; decisions F4, F11).
enum class StartKind : uint8_t {
    ColdOrReset,    // Power-on, any reset, forced-sleep wake: the restore table.
    DeepSleepWake,  // Ordinary timer/sensor wake from a regular deep sleep: the snapshot as it is.
};

// Why the chip reset or woke; for HELLO, the crash guard and counters
// (HLD section 18.1). New values go to the end only: the crash guard keeps
// them in flash (NVS), and the server treats unknown values as Other.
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
};

// A reset that a hang caused: the breadcrumb then says where (decision G7).
constexpr bool isHangReset(ResetReason r) {
    return r == ResetReason::Watchdog || r == ResetReason::Panic;
}

// The chip itself reset, as opposed to waking from a deep sleep of either
// kind. The boot epoch of the message numbering grows on exactly these: after a
// wake the numbering goes on from where it stood.
constexpr bool isChipReset(ResetReason r) {
    switch (r) {
        case ResetReason::PowerOn:
        case ResetReason::Brownout:
        case ResetReason::Panic:
        case ResetReason::Watchdog:
        case ResetReason::Software:
        case ResetReason::OtaReboot:
        case ResetReason::Other:
            return true;
        case ResetReason::DeepSleepWake:
        case ResetReason::ForcedSleep:
            return false;
    }
    return true;
}

// A value this image knows. A value read from flash may come from a newer
// image after a rollback: a value appended at the end keeps the format.
constexpr bool isKnownResetReason(ResetReason r) {
    switch (r) {
        case ResetReason::PowerOn:
        case ResetReason::DeepSleepWake:
        case ResetReason::Panic:
        case ResetReason::Watchdog:
        case ResetReason::Software:
        case ResetReason::OtaReboot:
        case ResetReason::ForcedSleep:
        case ResetReason::Brownout:
        case ResetReason::Other:
            return true;
    }
    return false;
}

const char* resetReasonName(ResetReason r);

} // namespace ubisum
