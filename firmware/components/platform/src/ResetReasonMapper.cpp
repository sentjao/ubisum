#include "platform/ResetReasonMapper.h"

namespace ubisum {

ResetReason ResetReasonMapper::fromChip(esp_reset_reason_t reason)
{
    switch (reason) {
        case ESP_RST_POWERON:
            return ResetReason::PowerOn;
        case ESP_RST_DEEPSLEEP:
            return ResetReason::DeepSleepWake;
        case ESP_RST_SW:
            return ResetReason::Software;
        // An exception, abort(), a failed assert; a CPU locked up.
        case ESP_RST_PANIC:
        case ESP_RST_CPU_LOCKUP:
            return ResetReason::Panic;
        // The task watchdog, the interrupt watchdog, the other watchdogs.
        case ESP_RST_TASK_WDT:
        case ESP_RST_INT_WDT:
        case ESP_RST_WDT:
            return ResetReason::Watchdog;
        // The supply sagged: counted by the power service, not a fault of the code.
        case ESP_RST_BROWNOUT:
        case ESP_RST_PWR_GLITCH:
            return ResetReason::Brownout;
        // The reset pin, debugging and programming, the rest.
        case ESP_RST_EXT:
        case ESP_RST_SDIO:
        case ESP_RST_USB:
        case ESP_RST_JTAG:
        case ESP_RST_EFUSE:
        case ESP_RST_UNKNOWN:
            return ResetReason::Other;
    }
    return ResetReason::Other;
}

} // namespace ubisum
