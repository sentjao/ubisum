#include "protocol/mapping/StateMachineErrorKindMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_StateMachineErrorKind StateMachineErrorKindMapper::toWire(StateMachineErrorKind value)
{
    switch (value) {
        case StateMachineErrorKind::InvalidAxisPair:
            return ubisum_device_protocol_v1_StateMachineErrorKind_STATE_MACHINE_ERROR_KIND_INVALID_AXIS_PAIR;
        case StateMachineErrorKind::TransitionToSameState:
            return ubisum_device_protocol_v1_StateMachineErrorKind_STATE_MACHINE_ERROR_KIND_TRANSITION_TO_SAME_STATE;
    }
    return ubisum_device_protocol_v1_StateMachineErrorKind_STATE_MACHINE_ERROR_KIND_UNSPECIFIED;
}

std::optional<StateMachineErrorKind> StateMachineErrorKindMapper::fromWire(ubisum_device_protocol_v1_StateMachineErrorKind value)
{
    switch (value) {
        case ubisum_device_protocol_v1_StateMachineErrorKind_STATE_MACHINE_ERROR_KIND_INVALID_AXIS_PAIR:
            return StateMachineErrorKind::InvalidAxisPair;
        case ubisum_device_protocol_v1_StateMachineErrorKind_STATE_MACHINE_ERROR_KIND_TRANSITION_TO_SAME_STATE:
            return StateMachineErrorKind::TransitionToSameState;
        case ubisum_device_protocol_v1_StateMachineErrorKind_STATE_MACHINE_ERROR_KIND_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
