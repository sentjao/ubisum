#include "platform/WakeReasonMapper.h"
#include "esp_sleep.h"

namespace ubisum {

namespace {

bool hasCause(uint32_t causes, esp_sleep_source_t cause)
{
    return (causes & (1u << static_cast<uint32_t>(cause))) != 0;
}

} // namespace

uint32_t WakeReasonMapper::fromChip(uint32_t causes, uint64_t ext1Pins, std::span<const WakePin> pins)
{
    uint32_t wake = 0;
    if (hasCause(causes, ESP_SLEEP_WAKEUP_TIMER))
    {
        wake |= static_cast<uint32_t>(WakeReason::Timer);
    }
    if (!hasCause(causes, ESP_SLEEP_WAKEUP_EXT1))
        return wake;
    for (const WakePin& pin : pins)
    {
        if ((ext1Pins & (1ull << pin.gpio)) != 0)
        {
            wake |= static_cast<uint32_t>(pin.reason);
        }
    }
    return wake;
}

} // namespace ubisum
