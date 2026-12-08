#include "protocol/mapping/ContractIdMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_ContractId ContractIdMapper::toWire(ContractViolationKind value)
{
    switch (value) {
        case ContractViolationKind::DoubleRegistration:
            return ubisum_device_protocol_v1_ContractId_CONTRACT_ID_DOUBLE_REGISTRATION;
        case ContractViolationKind::RegistrationAfterLoopStart:
            return ubisum_device_protocol_v1_ContractId_CONTRACT_ID_REGISTRATION_AFTER_LOOP_START;
        case ContractViolationKind::ArmOutsideLoopOrBusy:
            return ubisum_device_protocol_v1_ContractId_CONTRACT_ID_ARM_OUTSIDE_LOOP_OR_BUSY;
        case ContractViolationKind::DestroyedAfterLoopStart:
            return ubisum_device_protocol_v1_ContractId_CONTRACT_ID_DESTROYED_AFTER_LOOP_START;
        case ContractViolationKind::CommandInDepleted:
            return ubisum_device_protocol_v1_ContractId_CONTRACT_ID_COMMAND_IN_DEPLETED;
        case ContractViolationKind::BeginWhileBusy:
            return ubisum_device_protocol_v1_ContractId_CONTRACT_ID_BEGIN_WHILE_BUSY;
    }
    return ubisum_device_protocol_v1_ContractId_CONTRACT_ID_UNSPECIFIED;
}

std::optional<ContractViolationKind> ContractIdMapper::fromWire(ubisum_device_protocol_v1_ContractId value)
{
    switch (value) {
        case ubisum_device_protocol_v1_ContractId_CONTRACT_ID_DOUBLE_REGISTRATION:
            return ContractViolationKind::DoubleRegistration;
        case ubisum_device_protocol_v1_ContractId_CONTRACT_ID_REGISTRATION_AFTER_LOOP_START:
            return ContractViolationKind::RegistrationAfterLoopStart;
        case ubisum_device_protocol_v1_ContractId_CONTRACT_ID_ARM_OUTSIDE_LOOP_OR_BUSY:
            return ContractViolationKind::ArmOutsideLoopOrBusy;
        case ubisum_device_protocol_v1_ContractId_CONTRACT_ID_DESTROYED_AFTER_LOOP_START:
            return ContractViolationKind::DestroyedAfterLoopStart;
        case ubisum_device_protocol_v1_ContractId_CONTRACT_ID_COMMAND_IN_DEPLETED:
            return ContractViolationKind::CommandInDepleted;
        case ubisum_device_protocol_v1_ContractId_CONTRACT_ID_BEGIN_WHILE_BUSY:
            return ContractViolationKind::BeginWhileBusy;
        case ubisum_device_protocol_v1_ContractId_CONTRACT_ID_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
