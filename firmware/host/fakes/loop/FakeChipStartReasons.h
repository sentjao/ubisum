#pragma once
#include "core/ResetReason.h"
#include "core/loop/IChipStartReasons.h"
#include "core/loop/StartFacts.h"

#include <cstdint>
#include <functional>

namespace ubisum::fakes {

// The chip's account of a start, set by the test.
class FakeChipStartReasons : public IChipStartReasons {
public:
    ResetReason      reason = ResetReason::PowerOn;
    uint32_t         wake = 0;
    bool             pendingVerify = false;
    ImageFingerprint image = {0xA1, 0xB2, 0xC3, 0xD4, 0x01, 0x02, 0x03, 0x04};
    std::function<void()> onRead;   // Optional: told when the reset reason is read.

    ResetReason resetReason() const override
    {
        if (onRead)
        {
            onRead();
        }
        return reason;
    }
    uint32_t wakeReasons() const override { return wake; }
    bool imagePendingVerify() const override { return pendingVerify; }
    ImageFingerprint imageFingerprint() const override { return image; }
};

} // namespace ubisum::fakes
