#pragma once
#include "core/Interface.h"
#include "core/ResetReason.h"
#include "core/loop/StartFacts.h"
#include <cstdint>

namespace ubisum {

// The chip's own account of why it started, translated one to one and without
// rules: the rules are StartFactsReader's. On the board: the reset reason, the
// wake-up causes, the state of the running image and its hash.
class IChipStartReasons : Interface {
public:
    virtual ~IChipStartReasons() = default;

    // PowerOn, DeepSleepWake, Software, Panic, Watchdog, Brownout or Other.
    virtual ResetReason resetReason() const = 0;
    // Mask of WakeReason; 0 when the start was not a wake from deep sleep.
    virtual uint32_t wakeReasons() const = 0;
    virtual bool imagePendingVerify() const = 0;
    virtual ImageFingerprint imageFingerprint() const = 0;
};

} // namespace ubisum
