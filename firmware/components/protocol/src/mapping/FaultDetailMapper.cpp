#include "protocol/mapping/FaultDetailMapper.h"
#include "core/Event.h"
#include "core/ResetReason.h"
#include "core/loop/FaultDetail.h"
#include "core/loop/OperationKind.h"
#include "core/loop/TimerTableData.h"
#include "protocol/mapping/AwakeLimitCauseMapper.h"
#include "protocol/mapping/ContractIdMapper.h"
#include "protocol/mapping/EventTypeMapper.h"
#include "protocol/mapping/MachineStateMapper.h"
#include "protocol/mapping/MovementMapper.h"
#include "protocol/mapping/OperationKindMapper.h"
#include "protocol/mapping/PowerModeMapper.h"
#include "protocol/mapping/ResetReasonMapper.h"
#include "protocol/mapping/SnapshotFieldMapper.h"
#include "protocol/mapping/StateMachineErrorKindMapper.h"
#include "protocol/mapping/TimerEntryMapper.h"
#include <cstddef>
#include <optional>

namespace ubisum::mapping {

namespace {

// An enum detail is read only when it lies inside the enum: a cast of a larger
// number would wrap into the enum's underlying type and name the wrong value.
bool isBelow(uint16_t detail, size_t count)
{
    return detail < count;
}

// The awake limit's cause, from its index in the detail's layout.
std::optional<ForcedCause> awakeCause(uint16_t index)
{
    for (ForcedCause cause : {ForcedCause::IdleLimit, ForcedCause::AwakeInPositionLimit,
                              ForcedCause::StateDurationLimit})
    {
        if (awakeCauseIndex(cause) == index)
            return cause;
    }
    return std::nullopt;
}

} // namespace

void FaultDetailMapper::fill(FaultKind kind, uint16_t detail, ubisum_device_protocol_v1_FaultRow& row)
{
    row.which_detail = 0;
    switch (kind) {
        case FaultKind::SourceLimit:
            if (isBelow(detail, kEventTypeCount))
            {
                row.which_detail = ubisum_device_protocol_v1_FaultRow_source_event_tag;
                row.detail.source_event = EventTypeMapper::toWire(static_cast<EventType>(detail));
            }
            return;
        case FaultKind::OperationTimeout:
        case FaultKind::ServiceDegraded:
            if (isBelow(detail, kOperationKindCount))
            {
                row.which_detail = ubisum_device_protocol_v1_FaultRow_operation_tag;
                row.detail.operation = OperationKindMapper::toWire(static_cast<OperationKind>(detail));
            }
            return;
        case FaultKind::AwakeLimit:
            fillAwakeLimit(detail, row);
            return;
        case FaultKind::WatchdogReset:
        case FaultKind::PanicReset:
            if (detail <= 0xFF && isKnownResetReason(static_cast<ResetReason>(detail)))
            {
                row.which_detail = ubisum_device_protocol_v1_FaultRow_reset_reason_tag;
                row.detail.reset_reason = ResetReasonMapper::toWire(static_cast<ResetReason>(detail));
            }
            return;
        case FaultKind::SafeMode:
            row.which_detail = ubisum_device_protocol_v1_FaultRow_faults_in_row_tag;
            row.detail.faults_in_row = detail;
            return;
        case FaultKind::StaleTimerEntry:
            if (isBelow(detail, kTimerEntryCount))
            {
                const auto entry = TimerEntryMapper::toWire(static_cast<TimerEntryId>(detail));
                if (entry)
                {
                    row.which_detail = ubisum_device_protocol_v1_FaultRow_timer_entry_tag;
                    row.detail.timer_entry = *entry;
                }
            }
            return;
        case FaultKind::ContractViolation:
            if (isBelow(detail, kContractViolationKindCount))
            {
                row.which_detail = ubisum_device_protocol_v1_FaultRow_contract_tag;
                row.detail.contract = ContractIdMapper::toWire(static_cast<ContractViolationKind>(detail));
            }
            return;
        case FaultKind::StateMachineError:
            if (isBelow(detail, kStateMachineErrorKindCount))
            {
                row.which_detail = ubisum_device_protocol_v1_FaultRow_state_machine_error_tag;
                row.detail.state_machine_error =
                    StateMachineErrorKindMapper::toWire(static_cast<StateMachineErrorKind>(detail));
            }
            return;
        // The record keeps esp_err_t cut to 16 bits; read back as signed, so
        // ESP_FAIL (kept as 0xFFFF) is -1 again. The codes in use lie below 0x8000.
        case FaultKind::StorageReadFailed:
        case FaultKind::StorageWriteFailed:
        case FaultKind::SnapshotLost:
        case FaultKind::SnapshotNotWritten:
            row.which_detail = ubisum_device_protocol_v1_FaultRow_platform_error_tag;
            row.detail.platform_error = static_cast<int16_t>(detail);
            return;
        case FaultKind::SnapshotPartial:
            if (SnapshotFieldMapper::toWireList(detail, row.detail.snapshot_fields))
            {
                row.which_detail = ubisum_device_protocol_v1_FaultRow_snapshot_fields_tag;
            }
            return;
    }
}

// The detail is a mixed-radix index of the cause and the machine's position;
// all four go to the wire as names.
void FaultDetailMapper::fillAwakeLimit(uint16_t detail, ubisum_device_protocol_v1_FaultRow& row)
{
    if (!isBelow(detail, kAwakeLimitDetails))
        return;
    const AwakeLimitDecoded decoded = decodeAwakeLimitDetail(detail);
    const auto cause = awakeCause(decoded.cause);
    if (!cause)
        return;
    const auto wireCause = AwakeLimitCauseMapper::toWire(*cause);
    if (!wireCause)
        return;
    ubisum_device_protocol_v1_AwakeLimitDetail& limit = row.detail.awake_limit;
    limit = ubisum_device_protocol_v1_AwakeLimitDetail_init_zero;
    limit.has_cause = true;
    limit.cause = *wireCause;
    limit.has_state = true;
    limit.state = MachineStateMapper::toWire(decoded.state);
    limit.has_movement = true;
    limit.movement = MovementMapper::toWire(decoded.movement);
    limit.has_power_mode = true;
    limit.power_mode = PowerModeMapper::toWire(decoded.power);
    row.which_detail = ubisum_device_protocol_v1_FaultRow_awake_limit_tag;
}

} // namespace ubisum::mapping
