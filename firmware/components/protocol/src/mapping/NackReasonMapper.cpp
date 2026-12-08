#include "protocol/mapping/NackReasonMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_NackReason NackReasonMapper::toWire(NackReason value)
{
    switch (value) {
        case NackReason::Busy:
            return ubisum_device_protocol_v1_NackReason_NACK_REASON_BUSY;
        case NackReason::InvalidLimit:
            return ubisum_device_protocol_v1_NackReason_NACK_REASON_INVALID_LIMIT;
        case NackReason::LowBattery:
            return ubisum_device_protocol_v1_NackReason_NACK_REASON_LOW_BATTERY;
        case NackReason::InvalidConfig:
            return ubisum_device_protocol_v1_NackReason_NACK_REASON_INVALID_CONFIG;
        case NackReason::UnknownCommand:
            return ubisum_device_protocol_v1_NackReason_NACK_REASON_UNKNOWN_COMMAND;
        case NackReason::InvalidCommand:
            return ubisum_device_protocol_v1_NackReason_NACK_REASON_INVALID_COMMAND;
        case NackReason::Stolen:
            return ubisum_device_protocol_v1_NackReason_NACK_REASON_STOLEN;
    }
    return ubisum_device_protocol_v1_NackReason_NACK_REASON_UNSPECIFIED;
}

std::optional<NackReason> NackReasonMapper::fromWire(ubisum_device_protocol_v1_NackReason value)
{
    switch (value) {
        case ubisum_device_protocol_v1_NackReason_NACK_REASON_BUSY:
            return NackReason::Busy;
        case ubisum_device_protocol_v1_NackReason_NACK_REASON_INVALID_LIMIT:
            return NackReason::InvalidLimit;
        case ubisum_device_protocol_v1_NackReason_NACK_REASON_LOW_BATTERY:
            return NackReason::LowBattery;
        case ubisum_device_protocol_v1_NackReason_NACK_REASON_INVALID_CONFIG:
            return NackReason::InvalidConfig;
        case ubisum_device_protocol_v1_NackReason_NACK_REASON_UNKNOWN_COMMAND:
            return NackReason::UnknownCommand;
        case ubisum_device_protocol_v1_NackReason_NACK_REASON_INVALID_COMMAND:
            return NackReason::InvalidCommand;
        case ubisum_device_protocol_v1_NackReason_NACK_REASON_STOLEN:
            return NackReason::Stolen;
        case ubisum_device_protocol_v1_NackReason_NACK_REASON_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
