#include "protocol/batch/StatusReportMapper.h"
#include "protocol/batch/LocationMapper.h"
#include "protocol/batch/TextField.h"
#include "protocol/mapping/CounterMapper.h"
#include "protocol/mapping/DepletedCauseMapper.h"
#include "protocol/mapping/MachineStateMapper.h"
#include "protocol/mapping/MovementMapper.h"
#include "protocol/mapping/PowerModeMapper.h"
#include "protocol/mapping/StateReasonMapper.h"
#include "protocol/mapping/WakeReasonMapper.h"
#include <cstddef>

namespace ubisum::batch {

using namespace ubisum::mapping;

static_assert(kCounterCount <= pb_arraysize(ubisum_device_protocol_v1_StatusReport, counters),
              "every counter this image measures fits the report");

void StatusReportMapper::fill(const OutboxItem& item, const StatusFacts& facts, const KnownLocation* location,
                              const Moment& created, ubisum_device_protocol_v1_StatusReport& report)
{
    const bool inIncident = item.state == State::Incident;

    report.has_state = true;
    report.state = MachineStateMapper::toWire(item.state);
    report.has_movement = true;
    report.movement = MovementMapper::toWire(item.movement);
    report.has_power_mode = true;
    report.power_mode = PowerModeMapper::toWire(item.powerMode);

    // The cause while depleted, and in the HELLO that leaves it: the cause of the period just left.
    const bool recovered = item.type == MessageType::Hello && item.helloReason == HelloReason::Recovered;
    if (item.powerMode == PowerMode::Depleted || recovered)
    {
        const auto cause = DepletedCauseMapper::toWire(item.depletedCause);
        report.has_depleted_cause = cause.has_value();
        if (cause)
            report.depleted_cause = *cause;
    }

    report.reasons_count = StateReasonMapper::toWireList(item.reasons, report.reasons);
    report.wake_reasons_count = WakeReasonMapper::toWireList(facts.wakeMask, report.wake_reasons);

    report.has_identity = true;
    fillIdentity(facts.identity, report.identity);
    report.has_battery = fillBattery(facts.battery, report.battery);
    report.has_radio = fillRadio(facts.radio, report.radio);
    // In INCIDENT whenever an observation is known; "the position is unknown" is the block left out.
    if (inIncident && location != nullptr)
        report.has_position = LocationMapper::fill(*location, created, report.position);
    report.has_outbox = true;
    fillOutbox(facts.outbox, inIncident, report.outbox);

    report.has_gnss_last_fix_age_s = facts.gnssLastFixAgeS.has_value();
    report.gnss_last_fix_age_s = facts.gnssLastFixAgeS.value_or(0);
    fillCounters(facts, report);
}

bool StatusReportMapper::fillBattery(const BatteryFacts& facts, ubisum_device_protocol_v1_Battery& battery)
{
    battery.has_rest_mv = facts.restMv.has_value();
    battery.rest_mv = facts.restMv.value_or(0);
    battery.has_min_load_mv = facts.minLoadMv.has_value();
    battery.min_load_mv = facts.minLoadMv.value_or(0);
    battery.has_brownout_resets = facts.brownoutResets.has_value();
    battery.brownout_resets = facts.brownoutResets.value_or(0);
    battery.has_temperature_c = facts.temperatureC.has_value();
    battery.temperature_c = facts.temperatureC.value_or(0);
    battery.has_external_power = facts.externalPower.has_value();
    battery.external_power = facts.externalPower.value_or(false);
    battery.has_charge_paused_hot = facts.chargePausedHot.has_value();
    battery.charge_paused_hot = facts.chargePausedHot.value_or(false);
    return battery.has_rest_mv || battery.has_min_load_mv || battery.has_brownout_resets ||
           battery.has_temperature_c || battery.has_external_power || battery.has_charge_paused_hot;
}

void StatusReportMapper::fillIdentity(const DeviceIdentity& facts, ubisum_device_protocol_v1_Identity& identity)
{
    identity.has_model = TextField::copy(facts.model, identity.model);
    identity.has_hw_rev = TextField::copy(facts.hwRev, identity.hw_rev);
    identity.has_fw_version = TextField::copy(facts.fwVersion, identity.fw_version);
    identity.has_config_schema = facts.configSchema.has_value();
    identity.config_schema = facts.configSchema.value_or(0);
}

bool StatusReportMapper::fillRadio(const RadioFacts& facts, ubisum_device_protocol_v1_Radio& radio)
{
    radio.has_rssi_dbm = facts.rssiDbm.has_value();
    radio.rssi_dbm = facts.rssiDbm.value_or(0);
    radio.has_plmn = TextField::copy(facts.plmn, radio.plmn);
    return radio.has_rssi_dbm || radio.has_plmn;
}

void StatusReportMapper::fillOutbox(const OutboxFacts& facts, bool inIncident, ubisum_device_protocol_v1_OutboxStatus& outbox)
{
    outbox.has_depth = true;
    outbox.depth = facts.depth;
    outbox.has_heartbeats_evicted = facts.heartbeatsEvicted.has_value();
    outbox.heartbeats_evicted = facts.heartbeatsEvicted.value_or(0);
    outbox.has_track_points_thinned = inIncident;
    outbox.track_points_thinned = inIncident ? facts.trackPointsThinned : 0;
    outbox.has_records_dropped_last_resort = facts.recordsDroppedLastResort.has_value();
    outbox.records_dropped_last_resort = facts.recordsDroppedLastResort.value_or(0);
}

// Every counter this image measures, those at 0 included: a missing counter
// means "not measured", so a zero must be sent to be told from it.
void StatusReportMapper::fillCounters(const StatusFacts& facts, ubisum_device_protocol_v1_StatusReport& report)
{
    report.counters_count = 0;
    if (!facts.counters)
        return;
    for (size_t index = 0; index < kCounterCount; ++index)
    {
        ubisum_device_protocol_v1_CounterValue& pair = report.counters[report.counters_count];
        pair.has_counter = true;
        pair.counter = CounterMapper::toWire(static_cast<Counter>(index));
        pair.has_value = true;
        pair.value = (*facts.counters)[index];
        ++report.counters_count;
    }
}

} // namespace ubisum::batch
