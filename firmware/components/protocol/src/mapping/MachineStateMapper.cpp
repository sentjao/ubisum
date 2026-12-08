#include "protocol/mapping/MachineStateMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_MachineState MachineStateMapper::toWire(State value)
{
    switch (value) {
        case State::Setup:
            return ubisum_device_protocol_v1_MachineState_MACHINE_STATE_SETUP;
        case State::Guard:
            return ubisum_device_protocol_v1_MachineState_MACHINE_STATE_GUARD;
        case State::Check:
            return ubisum_device_protocol_v1_MachineState_MACHINE_STATE_CHECK;
        case State::Trip:
            return ubisum_device_protocol_v1_MachineState_MACHINE_STATE_TRIP;
        case State::Incident:
            return ubisum_device_protocol_v1_MachineState_MACHINE_STATE_INCIDENT;
        case State::Service:
            return ubisum_device_protocol_v1_MachineState_MACHINE_STATE_SERVICE;
    }
    return ubisum_device_protocol_v1_MachineState_MACHINE_STATE_UNSPECIFIED;
}

std::optional<State> MachineStateMapper::fromWire(ubisum_device_protocol_v1_MachineState value)
{
    switch (value) {
        case ubisum_device_protocol_v1_MachineState_MACHINE_STATE_SETUP:
            return State::Setup;
        case ubisum_device_protocol_v1_MachineState_MACHINE_STATE_GUARD:
            return State::Guard;
        case ubisum_device_protocol_v1_MachineState_MACHINE_STATE_CHECK:
            return State::Check;
        case ubisum_device_protocol_v1_MachineState_MACHINE_STATE_TRIP:
            return State::Trip;
        case ubisum_device_protocol_v1_MachineState_MACHINE_STATE_INCIDENT:
            return State::Incident;
        case ubisum_device_protocol_v1_MachineState_MACHINE_STATE_SERVICE:
            return State::Service;
        case ubisum_device_protocol_v1_MachineState_MACHINE_STATE_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
