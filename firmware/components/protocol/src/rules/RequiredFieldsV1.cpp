#include "protocol/rules/RequiredFieldsV1.h"
#include <pb_common.h>
#include <cstddef>

namespace ubisum::rules {

namespace {

using enum RequiredKind;

// Shorter names for the table only.
#define V1(name) &ubisum_device_protocol_v1_##name##_msg
#define TAG(message, field) ubisum_device_protocol_v1_##message##_##field##_tag

constexpr RequiredRule kRules[] = {
    // The batch.
    {V1(Batch), Present, {TAG(Batch, v)}},
    {V1(Batch), Present, {TAG(Batch, device_id)}},
    {V1(Batch), Present, {TAG(Batch, boot_epoch)}},
    {V1(Batch), Present, {TAG(Batch, batch_id)}},
    {V1(Batch), Present, {TAG(Batch, reply_timeout_s)}},
    {V1(Batch), Present, {TAG(Batch, reply_faults)}},
    {V1(ReplyFaults), Present, {TAG(ReplyFaults, count)}},
    {V1(Item), Present, {TAG(Item, seq)}},
    {V1(Item), Oneof, {TAG(Item, heartbeat)}},
    // The bodies.
    {V1(StatusReport), Present, {TAG(StatusReport, state)}},
    {V1(StatusReport), Present, {TAG(StatusReport, movement)}},
    {V1(StatusReport), Present, {TAG(StatusReport, power_mode)}},
    {V1(StatusReport), Present, {TAG(StatusReport, identity)}},
    {V1(StatusReport), Present, {TAG(StatusReport, battery)}},
    {V1(StatusReport), Present, {TAG(StatusReport, radio)}},
    {V1(StatusReport), Present, {TAG(StatusReport, outbox)}},
    {V1(Identity), Present, {TAG(Identity, model)}},
    {V1(Identity), Present, {TAG(Identity, fw_version)}},
    {V1(Battery), Present, {TAG(Battery, rest_mv)}},
    {V1(Radio), Present, {TAG(Radio, rssi_dbm)}},
    {V1(OutboxStatus), Present, {TAG(OutboxStatus, depth)}},
    {V1(Hello), Present, {TAG(Hello, report)}},
    {V1(Hello), Present, {TAG(Hello, reason)}},
    {V1(Location), AtLeastOneOf, {TAG(Location, gnss), TAG(Location, cells), TAG(Location, wifi)}},
    {V1(GnssFix), Present, {TAG(GnssFix, latitude_e7)}},
    {V1(GnssFix), Present, {TAG(GnssFix, longitude_e7)}},
    {V1(GnssFix), Present, {TAG(GnssFix, accuracy_m)}},
    {V1(CellScan), NonEmpty, {TAG(CellScan, cells)}},
    {V1(WifiScan), NonEmpty, {TAG(WifiScan, access_points)}},
    {V1(IncidentStart), NonEmpty, {TAG(IncidentStart, reasons)}},
    {V1(IncidentClosed), Present, {TAG(IncidentClosed, close_reason)}},
    {V1(Tamper), Present, {TAG(Tamper, antenna)}},
    {V1(OtaReport), Present, {TAG(OtaReport, outcome)}},
    {V1(OtaRolledBack), Present, {TAG(OtaRolledBack, from_version)}},
    {V1(OtaRolledBack), Present, {TAG(OtaRolledBack, reason)}},
    {V1(FaultReport), Present, {TAG(FaultReport, record_id)}},
    {V1(FaultReport), Present, {TAG(FaultReport, fw_version)}},
    {V1(FaultReport), AtLeastOneOf, {TAG(FaultReport, rows), TAG(FaultReport, accumulators), TAG(FaultReport, degraded)}},
    {V1(FaultRow), Present, {TAG(FaultRow, fault_id)}},
    {V1(FaultRow), Present, {TAG(FaultRow, kind)}},
    {V1(FaultRow), Present, {TAG(FaultRow, count)}},
    {V1(AwakeLimitDetail), Present, {TAG(AwakeLimitDetail, cause)}},
    {V1(AwakeLimitDetail), Present, {TAG(AwakeLimitDetail, state)}},
    {V1(AwakeLimitDetail), Present, {TAG(AwakeLimitDetail, movement)}},
    {V1(AwakeLimitDetail), Present, {TAG(AwakeLimitDetail, power_mode)}},
    {V1(SnapshotFields), NonEmpty, {TAG(SnapshotFields, fields)}},
    {V1(FaultAccumulators), Present, {TAG(FaultAccumulators, fault_id)}},
    {V1(DegradedServices), Present, {TAG(DegradedServices, fault_id)}},
    {V1(Breadcrumb), Present, {TAG(Breadcrumb, event_type)}},
    {V1(Breadcrumb), Present, {TAG(Breadcrumb, state)}},
    {V1(Breadcrumb), Present, {TAG(Breadcrumb, movement)}},
    {V1(Breadcrumb), Present, {TAG(Breadcrumb, power_mode)}},
    {V1(CounterValue), Present, {TAG(CounterValue, counter)}},
    {V1(CounterValue), Present, {TAG(CounterValue, value)}},
    {V1(TamperLoop), Present, {TAG(TamperLoop, antenna)}},
    {V1(TamperLoop), Present, {TAG(TamperLoop, state)}},
    {V1(Cell), Present, {TAG(Cell, plmn)}},
    {V1(Cell), Present, {TAG(Cell, tac)}},
    {V1(Cell), Present, {TAG(Cell, cell_id)}},
    {V1(WifiAp), Present, {TAG(WifiAp, bssid)}},
    {V1(CommandAck), Present, {TAG(CommandAck, cmd_seq)}},
    {V1(CommandNack), Present, {TAG(CommandNack, cmd_seq)}},
    {V1(CommandNack), Present, {TAG(CommandNack, reason)}},
    // The reply and the commands.
    {V1(Reply), Present, {TAG(Reply, v)}},
    {V1(Reply), Present, {TAG(Reply, device_id)}},
    {V1(Reply), Present, {TAG(Reply, batch_digest)}},
    {V1(Reply), ExactlyOneOf, {TAG(Reply, ack_batch), TAG(Reply, refused_batch), TAG(Reply, deferred_batch)}},
    {V1(Reply), Present, {TAG(Reply, server_time_unix_s)}},
    {V1(FaultAck), Present, {TAG(FaultAck, record_id)}},
    {V1(Command), Present, {TAG(Command, cmd_seq)}},
    {V1(Command), Oneof, {TAG(Command, stolen)}},
    {V1(CloseIncident), Present, {TAG(CloseIncident, incident_id)}},
    {V1(CloseStolen), Present, {TAG(CloseStolen, incident_id)}},
    {V1(SetConfig), Present, {TAG(SetConfig, config)}},
    {V1(SetConfig), Present, {TAG(SetConfig, config_hash)}},
    {V1(Ota), Present, {TAG(Ota, time_limit_s)}},
    {V1(Ota), Present, {TAG(Ota, image_path)}},
};

#undef V1
#undef TAG

// Whether the field the iterator stands on holds a value. A callback field
// cannot be seen: it counts as set, its elements checked where they are
// written or read.
bool holdsValue(const pb_field_iter_t& field)
{
    if (PB_ATYPE(field.type) == PB_ATYPE_CALLBACK)
        return true;
    switch (PB_HTYPE(field.type)) {
        case PB_HTYPE_OPTIONAL:
            return field.pSize == nullptr || *static_cast<const bool*>(field.pSize);
        case PB_HTYPE_REPEATED:
            return *static_cast<const pb_size_t*>(field.pSize) > 0;
        case PB_HTYPE_ONEOF:
            return *static_cast<const pb_size_t*>(field.pSize) == field.tag;
        default:
            return true;
    }
}

bool holdsValue(const pb_msgdesc_t* message, const void* data, pb_size_t tag)
{
    pb_field_iter_t field;
    if (!pb_field_iter_begin_const(&field, message, data) || !pb_field_iter_find(&field, tag))
        return false;
    return holdsValue(field);
}

bool oneofSet(const pb_msgdesc_t* message, const void* data, pb_size_t memberTag)
{
    pb_field_iter_t field;
    if (!pb_field_iter_begin_const(&field, message, data) || !pb_field_iter_find(&field, memberTag))
        return false;
    return *static_cast<const pb_size_t*>(field.pSize) != 0;
}

bool holds(const RequiredRule& rule, const void* data)
{
    size_t count = 0;
    for (pb_size_t tag : rule.tags)
    {
        if (tag != 0 && holdsValue(rule.message, data, tag))
            ++count;
    }
    switch (rule.kind) {
        case Present:
        case NonEmpty:
        case AtLeastOneOf:
            return count >= 1;
        case ExactlyOneOf:
            return count == 1;
        case Oneof:
            return oneofSet(rule.message, data, rule.tags[0]);
    }
    return false;
}

} // namespace

std::span<const RequiredRule> RequiredFieldsV1::rules()
{
    return kRules;
}

std::optional<MissingField> RequiredFieldsV1::firstMissing(const pb_msgdesc_t* message, const void* data)
{
    for (const RequiredRule& rule : kRules)
    {
        if (rule.message == message && !holds(rule, data))
            return MissingField{message, rule};
    }

    pb_field_iter_t field;
    if (!pb_field_iter_begin_const(&field, message, data))
        return std::nullopt;
    do
    {
        if (PB_LTYPE_IS_SUBMSG(field.type) == 0 || PB_ATYPE(field.type) != PB_ATYPE_STATIC)
            continue;
        if (!holdsValue(field))
            continue;
        const size_t count = PB_HTYPE(field.type) == PB_HTYPE_REPEATED ? *static_cast<const pb_size_t*>(field.pSize) : 1;
        for (size_t index = 0; index < count; ++index)
        {
            const void* element = static_cast<const uint8_t*>(field.pData) + index * field.data_size;
            const auto missing = firstMissing(field.submsg_desc, element);
            if (missing)
                return missing;
        }
    } while (pb_field_iter_next(&field));
    return std::nullopt;
}

} // namespace ubisum::rules
