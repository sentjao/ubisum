#include "protocol/mapping/SnapshotFieldMapper.h"
#include <cstddef>

namespace ubisum::mapping {

ubisum_device_protocol_v1_SnapshotField SnapshotFieldMapper::toWire(SnapshotField value)
{
    switch (value) {
        case SnapshotField::State:
            return ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_STATE;
        case SnapshotField::Movement:
            return ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_MOVEMENT;
        case SnapshotField::PowerMode:
            return ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_POWER_MODE;
        case SnapshotField::Reasons:
            return ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_REASONS;
        case SnapshotField::PrimaryReason:
            return ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_PRIMARY_REASON;
        case SnapshotField::IncidentId:
            return ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_INCIDENT_ID;
        case SnapshotField::MovementConfirmed:
            return ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_MOVEMENT_CONFIRMED;
        case SnapshotField::IncidentTxStep:
            return ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_INCIDENT_TX_STEP;
        case SnapshotField::DepletedCause:
            return ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_DEPLETED_CAUSE;
        case SnapshotField::LastCmdSeq:
            return ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_LAST_CMD_SEQ;
    }
    return ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_UNSPECIFIED;
}

std::optional<SnapshotField> SnapshotFieldMapper::fromWire(ubisum_device_protocol_v1_SnapshotField value)
{
    switch (value) {
        case ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_STATE:
            return SnapshotField::State;
        case ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_MOVEMENT:
            return SnapshotField::Movement;
        case ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_POWER_MODE:
            return SnapshotField::PowerMode;
        case ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_REASONS:
            return SnapshotField::Reasons;
        case ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_PRIMARY_REASON:
            return SnapshotField::PrimaryReason;
        case ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_INCIDENT_ID:
            return SnapshotField::IncidentId;
        case ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_MOVEMENT_CONFIRMED:
            return SnapshotField::MovementConfirmed;
        case ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_INCIDENT_TX_STEP:
            return SnapshotField::IncidentTxStep;
        case ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_DEPLETED_CAUSE:
            return SnapshotField::DepletedCause;
        case ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_LAST_CMD_SEQ:
            return SnapshotField::LastCmdSeq;
        case ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

static_assert(kSnapshotFieldCount <= sizeof(ubisum_device_protocol_v1_SnapshotFields{}.fields)
                  / sizeof(ubisum_device_protocol_v1_SnapshotFields{}.fields[0]),
              "every snapshot field fits the wire's list");

bool SnapshotFieldMapper::toWireList(uint16_t mask, ubisum_device_protocol_v1_SnapshotFields& fields)
{
    fields.fields_count = 0;
    for (size_t bit = 0; bit < kSnapshotFieldCount; ++bit)
    {
        if ((mask & (1u << bit)) == 0)
            continue;
        fields.fields[fields.fields_count] = toWire(static_cast<SnapshotField>(bit));
        ++fields.fields_count;
    }
    return fields.fields_count > 0;
}

} // namespace ubisum::mapping
