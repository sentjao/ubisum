#pragma once
#include "core/loop/IChipStartReasons.h"

namespace ubisum {

// The chip's account of this start: the reset reason, the wake-up causes, the
// state of the running image and its hash. Translated, never judged: the rules
// are the core's. Read before automatic light sleep is enabled, which changes
// the wake-up causes.
class EspChipStartReasons : public IChipStartReasons {
public:
    ResetReason resetReason() const override;
    uint32_t wakeReasons() const override;
    // Waiting to be confirmed only when ESP-IDF says so plainly; an image
    // without OTA data (the factory one, one flashed by cable) never waits,
    // and an error never stops the start.
    bool imagePendingVerify() const override;
    // The first bytes of the running image's ELF hash.
    ImageFingerprint imageFingerprint() const override;
};

} // namespace ubisum
