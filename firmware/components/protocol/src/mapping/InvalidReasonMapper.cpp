#include "protocol/mapping/InvalidReasonMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_InvalidReason InvalidReasonMapper::toWire(InvalidReason value)
{
    switch (value) {
        case InvalidReason::FieldMissing:
            return ubisum_device_protocol_v1_InvalidReason_INVALID_REASON_FIELD_MISSING;
        case InvalidReason::FieldOutOfRange:
            return ubisum_device_protocol_v1_InvalidReason_INVALID_REASON_FIELD_OUT_OF_RANGE;
        case InvalidReason::Undecodable:
            return ubisum_device_protocol_v1_InvalidReason_INVALID_REASON_UNDECODABLE;
    }
    return ubisum_device_protocol_v1_InvalidReason_INVALID_REASON_UNSPECIFIED;
}

std::optional<InvalidReason> InvalidReasonMapper::fromWire(ubisum_device_protocol_v1_InvalidReason value)
{
    switch (value) {
        case ubisum_device_protocol_v1_InvalidReason_INVALID_REASON_FIELD_MISSING:
            return InvalidReason::FieldMissing;
        case ubisum_device_protocol_v1_InvalidReason_INVALID_REASON_FIELD_OUT_OF_RANGE:
            return InvalidReason::FieldOutOfRange;
        case ubisum_device_protocol_v1_InvalidReason_INVALID_REASON_UNDECODABLE:
            return InvalidReason::Undecodable;
        case ubisum_device_protocol_v1_InvalidReason_INVALID_REASON_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
