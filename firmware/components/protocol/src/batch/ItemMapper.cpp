#include "protocol/batch/ItemMapper.h"
#include "protocol/batch/FaultReportMapper.h"
#include "protocol/batch/LocationMapper.h"
#include "protocol/batch/StatusReportMapper.h"
#include "protocol/constants/ProtocolLimits.h"
#include "protocol/mapping/AntennaMapper.h"
#include "protocol/mapping/HelloReasonMapper.h"
#include "protocol/mapping/OtaOutcomeMapper.h"
#include "protocol/mapping/ResetReasonMapper.h"
#include "protocol/mapping/StateReasonMapper.h"
#include <cstddef>

namespace ubisum::batch {

using namespace ubisum::mapping;

namespace {

// The incident the item belongs to, by its type: the incident's own items
// always carry it; a status report exactly when the device is in INCIDENT;
// an OTA report and a fault report never.
bool carriesIncident(const OutboxItem& item)
{
    switch (item.type) {
        case MessageType::IncidentStart:
        case MessageType::IncidentClosed:
        case MessageType::Tamper:
            return true;
        case MessageType::Hello:
        case MessageType::Heartbeat:
        case MessageType::BatteryDead:
            return item.state == State::Incident;
        case MessageType::OtaReport:
        case MessageType::FaultReport:
            return false;
    }
    return false;
}

} // namespace

bool ItemMapper::fill(const ItemSource& source, const Moment& now, ubisum_device_protocol_v1_Item& item)
{
    if (source.item == nullptr)
        return false;
    fillHeader(source, now, item);
    return fillBody(source, item);
}

void ItemMapper::fillHeader(const ItemSource& source, const Moment& now, ubisum_device_protocol_v1_Item& item)
{
    const OutboxItem& from = *source.item;
    item.has_seq = from.seq != 0;
    item.seq = from.seq;

    // The time of day only when the clock was known, never below the floor;
    // its sync age always with it.
    const auto& utc = source.created.utc;
    if (utc && utc->unixS >= constants::kTimeFloorUnixS)
    {
        item.has_ts_unix_s = true;
        item.ts_unix_s = utc->unixS;
        item.has_sync_age_s = true;
        item.sync_age_s = utc->syncAgeS;
    }

    // The monotonic age only inside the item's own epoch: after a chip reset
    // the clock started again, and an old tick says nothing.
    if (source.created.bootEpoch == now.bootEpoch && now.monotonicUs >= source.created.monotonicUs)
    {
        item.has_age_ms = true;
        item.age_ms = (now.monotonicUs - source.created.monotonicUs) / 1000;
    }

    item.has_incident_id = from.incidentId != 0 && carriesIncident(from);
    item.incident_id = item.has_incident_id ? from.incidentId : 0;
}

bool ItemMapper::fillBody(const ItemSource& source, ubisum_device_protocol_v1_Item& item)
{
    const OutboxItem& from = *source.item;
    switch (from.type) {
        case MessageType::Hello:
            item.which_body = ubisum_device_protocol_v1_Item_hello_tag;
            return fillHello(source, item.body.hello);
        case MessageType::Heartbeat:
            if (source.status == nullptr)
                return false;
            item.which_body = ubisum_device_protocol_v1_Item_heartbeat_tag;
            StatusReportMapper::fill(from, *source.status, source.location, source.created, item.body.heartbeat);
            return true;
        case MessageType::BatteryDead:
            if (source.status == nullptr)
                return false;
            item.which_body = ubisum_device_protocol_v1_Item_battery_dead_tag;
            StatusReportMapper::fill(from, *source.status, source.location, source.created, item.body.battery_dead);
            return true;
        case MessageType::IncidentStart:
            item.which_body = ubisum_device_protocol_v1_Item_incident_start_tag;
            fillIncidentStart(source, item.body.incident_start);
            return true;
        case MessageType::IncidentClosed:
            item.which_body = ubisum_device_protocol_v1_Item_incident_closed_tag;
            fillIncidentClosed(source, item.body.incident_closed);
            return true;
        case MessageType::Tamper:
            item.which_body = ubisum_device_protocol_v1_Item_tamper_tag;
            item.body.tamper.has_antenna = true;
            item.body.tamper.antenna = AntennaMapper::toWire(from.antenna);
            return true;
        case MessageType::OtaReport:
            item.which_body = ubisum_device_protocol_v1_Item_ota_report_tag;
            item.body.ota_report.has_outcome = true;
            item.body.ota_report.outcome = OtaOutcomeMapper::toWire(from.ota);
            return true;
        case MessageType::FaultReport:
            if (source.faultReport == nullptr)
                return false;
            item.which_body = ubisum_device_protocol_v1_Item_fault_report_tag;
            return FaultReportMapper::fill(*source.faultReport, item.body.fault_report);
    }
    return false;
}

bool ItemMapper::fillHello(const ItemSource& source, ubisum_device_protocol_v1_Hello& hello)
{
    if (source.status == nullptr)
        return false;
    const OutboxItem& from = *source.item;
    hello.has_report = true;
    StatusReportMapper::fill(from, *source.status, source.location, source.created, hello.report);
    hello.has_reason = true;
    hello.reason = HelloReasonMapper::toWire(from.helloReason);

    hello.has_reset_reason = from.helloReason == HelloReason::Reset;
    if (hello.has_reset_reason)
        hello.reset_reason = ResetReasonMapper::toWire(from.resetReason);

    hello.last_crash_reasons_count = 0;
    if (from.helloReason == HelloReason::SafeMode)
    {
        constexpr size_t kBound = pb_arraysize(ubisum_device_protocol_v1_Hello, last_crash_reasons);
        for (ResetReason reason : source.status->lastCrashReasons)
        {
            if (hello.last_crash_reasons_count == kBound)
                break;
            hello.last_crash_reasons[hello.last_crash_reasons_count] = ResetReasonMapper::toWire(reason);
            ++hello.last_crash_reasons_count;
        }
    }
    return true;
}

void ItemMapper::fillIncidentStart(const ItemSource& source, ubisum_device_protocol_v1_IncidentStart& start)
{
    const OutboxItem& from = *source.item;
    start.reasons_count = StateReasonMapper::toWireList(from.reasons, start.reasons);
    if (source.location != nullptr)
        start.has_last_known_position = LocationMapper::fill(*source.location, source.created, start.last_known_position);
    if (source.status != nullptr)
        start.has_battery = StatusReportMapper::fillBattery(source.status->battery, start.battery);
    start.has_movement_confirmed = true;
    start.movement_confirmed = from.movementConfirmed;
    start.has_key_seen_ago_s = from.keySeenAgoS != kKeySeenUnknown;
    start.key_seen_ago_s = start.has_key_seen_ago_s ? from.keySeenAgoS : 0;
}

void ItemMapper::fillIncidentClosed(const ItemSource& source, ubisum_device_protocol_v1_IncidentClosed& closed)
{
    const OutboxItem& from = *source.item;
    closed.has_close_reason = true;
    closed.close_reason = StateReasonMapper::toWire(from.closeReason);

    const bool byKey = from.closeReason == StateReason::Token || from.closeReason == StateReason::Phone;
    closed.has_key_id = byKey && from.keyId != 0;
    closed.key_id = closed.has_key_id ? from.keyId : 0;

    closed.has_movement_duration_ms = from.closeReason == StateReason::ShortMovement;
    closed.movement_duration_ms = closed.has_movement_duration_ms ? from.movementDurationMs : 0;

    if (source.status != nullptr)
    {
        closed.has_track_points_thinned = true;
        closed.track_points_thinned = source.status->outbox.trackPointsThinned;
    }
}

} // namespace ubisum::batch
