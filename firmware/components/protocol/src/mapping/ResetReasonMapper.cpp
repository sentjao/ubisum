#include "protocol/mapping/ResetReasonMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_ResetReason ResetReasonMapper::toWire(ResetReason value)
{
    switch (value) {
        case ResetReason::PowerOn:
            return ubisum_device_protocol_v1_ResetReason_RESET_REASON_POWER_ON;
        case ResetReason::DeepSleepWake:
            return ubisum_device_protocol_v1_ResetReason_RESET_REASON_DEEP_SLEEP_WAKE;
        case ResetReason::Panic:
            return ubisum_device_protocol_v1_ResetReason_RESET_REASON_PANIC;
        case ResetReason::Watchdog:
            return ubisum_device_protocol_v1_ResetReason_RESET_REASON_WATCHDOG;
        case ResetReason::Software:
            return ubisum_device_protocol_v1_ResetReason_RESET_REASON_SOFTWARE;
        case ResetReason::OtaReboot:
            return ubisum_device_protocol_v1_ResetReason_RESET_REASON_OTA_REBOOT;
        case ResetReason::ForcedSleep:
            return ubisum_device_protocol_v1_ResetReason_RESET_REASON_FORCED_SLEEP;
        case ResetReason::Brownout:
            return ubisum_device_protocol_v1_ResetReason_RESET_REASON_BROWNOUT;
        case ResetReason::Other:
            return ubisum_device_protocol_v1_ResetReason_RESET_REASON_OTHER;
    }
    return ubisum_device_protocol_v1_ResetReason_RESET_REASON_UNSPECIFIED;
}

std::optional<ResetReason> ResetReasonMapper::fromWire(ubisum_device_protocol_v1_ResetReason value)
{
    switch (value) {
        case ubisum_device_protocol_v1_ResetReason_RESET_REASON_POWER_ON:
            return ResetReason::PowerOn;
        case ubisum_device_protocol_v1_ResetReason_RESET_REASON_DEEP_SLEEP_WAKE:
            return ResetReason::DeepSleepWake;
        case ubisum_device_protocol_v1_ResetReason_RESET_REASON_PANIC:
            return ResetReason::Panic;
        case ubisum_device_protocol_v1_ResetReason_RESET_REASON_WATCHDOG:
            return ResetReason::Watchdog;
        case ubisum_device_protocol_v1_ResetReason_RESET_REASON_SOFTWARE:
            return ResetReason::Software;
        case ubisum_device_protocol_v1_ResetReason_RESET_REASON_OTA_REBOOT:
            return ResetReason::OtaReboot;
        case ubisum_device_protocol_v1_ResetReason_RESET_REASON_FORCED_SLEEP:
            return ResetReason::ForcedSleep;
        case ubisum_device_protocol_v1_ResetReason_RESET_REASON_BROWNOUT:
            return ResetReason::Brownout;
        case ubisum_device_protocol_v1_ResetReason_RESET_REASON_OTHER:
            return ResetReason::Other;
        case ubisum_device_protocol_v1_ResetReason_RESET_REASON_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
