#include "protocol/mapping/MovementMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_Movement MovementMapper::toWire(Movement value)
{
    switch (value) {
        case Movement::Stopped:
            return ubisum_device_protocol_v1_Movement_MOVEMENT_STOPPED;
        case Movement::Moving:
            return ubisum_device_protocol_v1_Movement_MOVEMENT_MOVING;
        case Movement::Stopped1Min:
            return ubisum_device_protocol_v1_Movement_MOVEMENT_STOPPED_1_MIN;
    }
    return ubisum_device_protocol_v1_Movement_MOVEMENT_UNSPECIFIED;
}

std::optional<Movement> MovementMapper::fromWire(ubisum_device_protocol_v1_Movement value)
{
    switch (value) {
        case ubisum_device_protocol_v1_Movement_MOVEMENT_STOPPED:
            return Movement::Stopped;
        case ubisum_device_protocol_v1_Movement_MOVEMENT_MOVING:
            return Movement::Moving;
        case ubisum_device_protocol_v1_Movement_MOVEMENT_STOPPED_1_MIN:
            return Movement::Stopped1Min;
        case ubisum_device_protocol_v1_Movement_MOVEMENT_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
