#include "protocol/mapping/FaultKindMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_FaultKind FaultKindMapper::toWire(FaultKind value)
{
    switch (value) {
        case FaultKind::SourceLimit:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SOURCE_LIMIT;
        case FaultKind::OperationTimeout:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_OPERATION_TIMEOUT;
        case FaultKind::AwakeLimit:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_AWAKE_LIMIT;
        case FaultKind::WatchdogReset:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_WATCHDOG_RESET;
        case FaultKind::PanicReset:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_PANIC_RESET;
        case FaultKind::SafeMode:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SAFE_MODE;
        case FaultKind::StaleTimerEntry:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STALE_TIMER_ENTRY;
        case FaultKind::ContractViolation:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_CONTRACT_VIOLATION;
        case FaultKind::ServiceDegraded:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SERVICE_DEGRADED;
        case FaultKind::StorageReadFailed:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STORAGE_READ_FAILED;
        case FaultKind::StorageWriteFailed:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STORAGE_WRITE_FAILED;
        case FaultKind::StateMachineError:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STATE_MACHINE_ERROR;
        case FaultKind::SnapshotLost:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SNAPSHOT_LOST;
        case FaultKind::SnapshotPartial:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SNAPSHOT_PARTIAL;
        case FaultKind::SnapshotNotWritten:
            return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SNAPSHOT_NOT_WRITTEN;
    }
    return ubisum_device_protocol_v1_FaultKind_FAULT_KIND_UNSPECIFIED;
}

std::optional<FaultKind> FaultKindMapper::fromWire(ubisum_device_protocol_v1_FaultKind value)
{
    switch (value) {
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SOURCE_LIMIT:
            return FaultKind::SourceLimit;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_OPERATION_TIMEOUT:
            return FaultKind::OperationTimeout;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_AWAKE_LIMIT:
            return FaultKind::AwakeLimit;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_WATCHDOG_RESET:
            return FaultKind::WatchdogReset;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_PANIC_RESET:
            return FaultKind::PanicReset;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SAFE_MODE:
            return FaultKind::SafeMode;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STALE_TIMER_ENTRY:
            return FaultKind::StaleTimerEntry;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_CONTRACT_VIOLATION:
            return FaultKind::ContractViolation;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SERVICE_DEGRADED:
            return FaultKind::ServiceDegraded;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STORAGE_READ_FAILED:
            return FaultKind::StorageReadFailed;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STORAGE_WRITE_FAILED:
            return FaultKind::StorageWriteFailed;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STATE_MACHINE_ERROR:
            return FaultKind::StateMachineError;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SNAPSHOT_LOST:
            return FaultKind::SnapshotLost;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SNAPSHOT_PARTIAL:
            return FaultKind::SnapshotPartial;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SNAPSHOT_NOT_WRITTEN:
            return FaultKind::SnapshotNotWritten;
        case ubisum_device_protocol_v1_FaultKind_FAULT_KIND_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
