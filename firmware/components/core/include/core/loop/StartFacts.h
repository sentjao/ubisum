#pragma once
#include "core/ResetReason.h"
#include <array>
#include <cstdint>

namespace ubisum {

// What woke the chip from deep sleep: a mask, several at once are possible.
// Which pin means what is known only to the platform.
enum class WakeReason : uint32_t {
    Timer   = 1u << 0,
    Motion  = 1u << 1,
    TamperA = 1u << 2,
    TamperB = 1u << 3,
    Pmu     = 1u << 4,
};

// The first bytes of the running image's hash: tells one firmware build from
// another. The crash counter belongs to one image at a time.
using ImageFingerprint = std::array<uint8_t, 8>;

// Why the chip started, read once at the top of the start and then passed on
// as a value. The device states (the sensor, the PMU, the tamper loops) are
// not here: their drivers read them and put them into their ports.
struct StartFacts {
    StartKind        kind               = StartKind::ColdOrReset;
    ResetReason      resetReason        = ResetReason::PowerOn;
    uint32_t         wake               = 0;      // Mask of WakeReason.
    // Set only when the chip woke from deep sleep with the forced-sleep mark:
    // after any reset the mark in RTC memory means nothing.
    bool             forcedSleepMark    = false;
    // The image runs for the first time after an OTA update and waits to be
    // confirmed; as the chip reports it.
    bool             imagePendingVerify = false;
    ImageFingerprint image              = {};
};

} // namespace ubisum
