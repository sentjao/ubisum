#pragma once
#include "core/loop/StartFacts.h"
#include <cstdint>
#include <span>

namespace ubisum {

// A pin that wakes the chip through ext1, and what its signal means.
struct WakePin {
    uint8_t    gpio;
    WakeReason reason;
};

// What woke the chip from deep sleep, in the core's terms.
class WakeReasonMapper {
public:
    WakeReasonMapper() = delete;

    // `causes`: the mask of esp_sleep_get_wakeup_causes(), one bit per cause.
    // `ext1Pins`: the mask of esp_sleep_get_ext1_wakeup_status(), one bit per
    // GPIO. `pins`: which pin means what. Each cause is looked at on its own;
    // causes the device never sets up are not reported. A start that was not
    // a wake gives 0.
    static uint32_t fromChip(uint32_t causes, uint64_t ext1Pins, std::span<const WakePin> pins);
};

} // namespace ubisum
