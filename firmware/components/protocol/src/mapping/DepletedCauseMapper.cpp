#include "protocol/mapping/DepletedCauseMapper.h"

namespace ubisum::mapping {

std::optional<ubisum_device_protocol_v1_DepletedCause> DepletedCauseMapper::toWire(DepletedCause value)
{
    switch (value) {
        case DepletedCause::None:
            return std::nullopt;
        case DepletedCause::Reserve:
            return ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_RESERVE;
        case DepletedCause::Brownouts:
            return ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_BROWNOUTS;
        case DepletedCause::Unrestored:
            return ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_UNRESTORED;
    }
    return std::nullopt;
}

std::optional<DepletedCause> DepletedCauseMapper::fromWire(ubisum_device_protocol_v1_DepletedCause value)
{
    switch (value) {
        case ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_RESERVE:
            return DepletedCause::Reserve;
        case ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_BROWNOUTS:
            return DepletedCause::Brownouts;
        case ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_UNRESTORED:
            return DepletedCause::Unrestored;
        case ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
