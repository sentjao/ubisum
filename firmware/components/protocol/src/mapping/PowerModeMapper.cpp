#include "protocol/mapping/PowerModeMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_PowerMode PowerModeMapper::toWire(PowerMode value)
{
    switch (value) {
        case PowerMode::Normal:
            return ubisum_device_protocol_v1_PowerMode_POWER_MODE_NORMAL;
        case PowerMode::Depleted:
            return ubisum_device_protocol_v1_PowerMode_POWER_MODE_DEPLETED;
    }
    return ubisum_device_protocol_v1_PowerMode_POWER_MODE_UNSPECIFIED;
}

std::optional<PowerMode> PowerModeMapper::fromWire(ubisum_device_protocol_v1_PowerMode value)
{
    switch (value) {
        case ubisum_device_protocol_v1_PowerMode_POWER_MODE_NORMAL:
            return PowerMode::Normal;
        case ubisum_device_protocol_v1_PowerMode_POWER_MODE_DEPLETED:
            return PowerMode::Depleted;
        case ubisum_device_protocol_v1_PowerMode_POWER_MODE_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
