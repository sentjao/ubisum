#include "protocol/mapping/AntennaMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_Antenna AntennaMapper::toWire(Antenna value)
{
    switch (value) {
        case Antenna::A:
            return ubisum_device_protocol_v1_Antenna_ANTENNA_LTE_A;
        case Antenna::B:
            return ubisum_device_protocol_v1_Antenna_ANTENNA_LTE_B;
    }
    return ubisum_device_protocol_v1_Antenna_ANTENNA_UNSPECIFIED;
}

std::optional<Antenna> AntennaMapper::fromWire(ubisum_device_protocol_v1_Antenna value)
{
    switch (value) {
        case ubisum_device_protocol_v1_Antenna_ANTENNA_LTE_A:
            return Antenna::A;
        case ubisum_device_protocol_v1_Antenna_ANTENNA_LTE_B:
            return Antenna::B;
        case ubisum_device_protocol_v1_Antenna_ANTENNA_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
