// The v1 required-field table: every item the writer makes meets it (the
// writers' asserts); clearing a field the table names is caught, clearing
// any other passes; and the "all set" check -- an item written with every
// value this image knows holds every field but those it has no source for.
#include "AllSet.h"
#include "core/Outbox.h"
#include "core/loop/FaultRecorder.h"
#include "protocol/batch/ItemMapper.h"
#include "protocol/rules/RequiredFieldsV1.h"
#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <set>
#include <string>

using namespace ubisum;
using namespace ubisum::batch;
using namespace ubisum::rules;
using namespace ubisum::tests;

namespace {

constexpr int64_t kNoon = 1'790'000'000;
constexpr uint32_t kEpoch = 8;

#define TAG(message, field) ubisum_device_protocol_v1_##message##_##field##_tag

Moment created(uint64_t seconds)
{
    return Moment{kEpoch, seconds * 1'000'000, UtcTime{kNoon + static_cast<int64_t>(seconds), 40}};
}

// Every fact this image can know, each with a value.
class FullItem : public ::testing::Test {
protected:
    FullItem()
    {
        facts.identity = DeviceIdentity{"UB-BIKE-1", "lilygo-t-sim7080g", "0.9.6+b231", 3};
        facts.battery = BatteryFacts{3900, 3600, 1, 24, true, false};
        facts.radio.rssiDbm = -71;
        std::memcpy(facts.radio.plmn, "42501", sizeof("42501"));
        facts.outbox = OutboxFacts{2, 5, 9, 0};
        facts.wakeMask = static_cast<uint32_t>(WakeReason::Motion);
        facts.counters = std::array<uint32_t, kCounterCount>{};
        facts.gnssLastFixAgeS = 600;
        facts.lastCrashReasons = crashes;

        cells[0].tac = 4;
        cells[0].cellId = 77;
        cells[0].rsrpDbm = -90;
        cells[0].serving = true;
        std::memcpy(cells[0].plmn, "42501", sizeof("42501"));
        aps[0].bssid = {1, 2, 3, 4, 5, 6};
        aps[0].rssiDbm = -60;
        location.gnss = GnssObservation{1, 2, 3, created(90)};
        location.cells = CellScanObservation{cells, created(95)};
        location.wifi = WifiScanObservation{aps, created(95)};

        outboxItem.seq = 140;
        outboxItem.state = State::Incident;
        outboxItem.incidentId = 140;
        outboxItem.reasons = StateReasons::of(StateReason::NoKey);
        outboxItem.keySeenAgoS = 60;
        source.item = &outboxItem;
        source.created = created(100);
        source.status = &facts;
        source.location = &location;
    }

    void write()
    {
        std::memset(&item, 0, sizeof(item));
        ASSERT_TRUE(ItemMapper::fill(source, created(160), item));
    }

    std::set<std::string> unset() const
    {
        const auto list = unsetFields(&ubisum_device_protocol_v1_Item_msg, &item);
        return {list.begin(), list.end()};
    }

    ResetReason crashes[2] = {ResetReason::Panic, ResetReason::Watchdog};
    std::array<CellObservation, 1> cells{};
    std::array<WifiApObservation, 1> aps{};
    KnownLocation location;
    StatusFacts facts;
    OutboxItem outboxItem;
    ItemSource source;
    ubisum_device_protocol_v1_Item item = ubisum_device_protocol_v1_Item_init_zero;
};

// The fields of a status report this image has no source for yet: the
// capabilities, the health marks, the tamper loops, the BLE status, the
// clock source and the serving cell.
std::set<std::string> statusWithoutSource(const std::string& report)
{
    return {
        report + "." + tagPath({TAG(StatusReport, health_marks)}),
        report + "." + tagPath({TAG(StatusReport, tamper_loops)}),
        report + "." + tagPath({TAG(StatusReport, ble)}),
        report + "." + tagPath({TAG(StatusReport, clock_source)}),
        report + "." + tagPath({TAG(StatusReport, identity), TAG(Identity, capabilities)}),
        report + "." + tagPath({TAG(StatusReport, radio), TAG(Radio, serving_cell)}),
    };
}

} // namespace

TEST_F(FullItem, HeartbeatInIncident)
{
    outboxItem.type = MessageType::Heartbeat;
    write();
    EXPECT_EQ(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Item_msg, &item), std::nullopt);
    auto expected = statusWithoutSource(tagPath({TAG(Item, heartbeat)}));
    expected.insert(tagPath({TAG(Item, heartbeat), TAG(StatusReport, depleted_cause)}));  // Not DEPLETED.
    EXPECT_EQ(unset(), expected);
}

TEST_F(FullItem, HelloSafeMode)
{
    outboxItem.type = MessageType::Hello;
    outboxItem.helloReason = HelloReason::SafeMode;
    write();
    EXPECT_EQ(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Item_msg, &item), std::nullopt);
    auto expected = statusWithoutSource(tagPath({TAG(Item, hello), TAG(Hello, report)}));
    expected.insert(tagPath({TAG(Item, hello), TAG(Hello, report), TAG(StatusReport, depleted_cause)}));
    expected.insert(tagPath({TAG(Item, hello), TAG(Hello, reset_reason)}));  // RESET only.
    EXPECT_EQ(unset(), expected);
}

TEST_F(FullItem, BatteryDead)
{
    outboxItem.type = MessageType::BatteryDead;
    outboxItem.powerMode = PowerMode::Depleted;
    outboxItem.depletedCause = DepletedCause::Brownouts;
    write();
    EXPECT_EQ(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Item_msg, &item), std::nullopt);
    EXPECT_EQ(unset(), statusWithoutSource(tagPath({TAG(Item, battery_dead)})));
}

TEST_F(FullItem, IncidentStart)
{
    outboxItem.type = MessageType::IncidentStart;
    write();
    EXPECT_EQ(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Item_msg, &item), std::nullopt);
    EXPECT_EQ(unset(), std::set<std::string>{});
}

TEST_F(FullItem, IncidentClosedByKeyAndAsAShortMovement)
{
    outboxItem.type = MessageType::IncidentClosed;
    outboxItem.closeReason = StateReason::Phone;
    outboxItem.keyId = 2;
    write();
    EXPECT_EQ(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Item_msg, &item), std::nullopt);
    EXPECT_EQ(unset(), (std::set<std::string>{tagPath({TAG(Item, incident_closed), TAG(IncidentClosed, movement_duration_ms)})}));

    outboxItem.closeReason = StateReason::ShortMovement;
    write();
    EXPECT_EQ(unset(), (std::set<std::string>{tagPath({TAG(Item, incident_closed), TAG(IncidentClosed, key_id)})}));
}

TEST_F(FullItem, TamperAndOtaReport)
{
    outboxItem.type = MessageType::Tamper;
    write();
    EXPECT_EQ(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Item_msg, &item), std::nullopt);
    EXPECT_EQ(unset(), std::set<std::string>{});

    outboxItem.type = MessageType::OtaReport;
    outboxItem.ota = OtaOutcome::Error;
    write();
    EXPECT_EQ(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Item_msg, &item), std::nullopt);
    EXPECT_EQ(unset(), (std::set<std::string>{tagPath({TAG(Item, incident_id)})})) << "never in an OTA report";
}

TEST_F(FullItem, FaultReport)
{
    FaultReportSnapshot snapshot;
    snapshot.recordId = 12;
    snapshot.rowCount = 2;
    snapshot.rows[0] = FaultRow{5, FaultKind::AwakeLimit, FaultRowState::Frozen, 26, 3, {}};
    snapshot.rows[1] = FaultRow{6, FaultKind::SnapshotPartial, FaultRowState::Frozen, 0x3, 1, {}};
    snapshot.accumulatorsId = 7;
    snapshot.degradedMaskId = 8;
    snapshot.degradedMask = 1u;
    FaultReportFacts report{&snapshot, BreadcrumbAtReset{0, 1, 0, 0}, State::Guard, Movement::Stopped, PowerMode::Normal, "0.9.6"};
    source.faultReport = &report;
    outboxItem.type = MessageType::FaultReport;
    write();
    EXPECT_EQ(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Item_msg, &item), std::nullopt);
    EXPECT_EQ(unset(), (std::set<std::string>{tagPath({TAG(Item, incident_id)})}));
}

// Without the battery the status report misses what the table requires.
TEST_F(FullItem, AMissingBatteryIsCaught)
{
    outboxItem.type = MessageType::Heartbeat;
    facts.battery = BatteryFacts{};
    write();
    const auto missing = RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Item_msg, &item);
    ASSERT_TRUE(missing);
    EXPECT_EQ(missing->message, &ubisum_device_protocol_v1_StatusReport_msg);
    EXPECT_EQ(missing->rule.tags[0], TAG(StatusReport, battery));
}

// From a full status report, each field cleared in turn: the table names it
// exactly when clearing it is caught -- so a field added within v1 never
// becomes required by accident.
TEST_F(FullItem, ClearingEachFieldOfTheStatusReport)
{
    outboxItem.type = MessageType::Heartbeat;
    write();
    const ubisum_device_protocol_v1_Item full = item;

    pb_field_iter_t field;
    ASSERT_TRUE(pb_field_iter_begin(&field, &ubisum_device_protocol_v1_StatusReport_msg, &item.body.heartbeat));
    std::set<pb_size_t> required;
    for (const RequiredRule& rule : RequiredFieldsV1::rules())
    {
        if (rule.message == &ubisum_device_protocol_v1_StatusReport_msg)
            required.insert(rule.tags[0]);
    }
    do
    {
        item = full;
        pb_field_iter_t same;
        ASSERT_TRUE(pb_field_iter_begin(&same, &ubisum_device_protocol_v1_StatusReport_msg, &item.body.heartbeat));
        ASSERT_TRUE(pb_field_iter_find(&same, field.tag));
        if (PB_HTYPE(same.type) == PB_HTYPE_OPTIONAL)
            *static_cast<bool*>(same.pSize) = false;
        else if (PB_HTYPE(same.type) == PB_HTYPE_REPEATED)
            *static_cast<pb_size_t*>(same.pSize) = 0;
        const auto missing = RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Item_msg, &item);
        EXPECT_EQ(missing.has_value(), required.count(field.tag) == 1) << "field " << field.tag;
    } while (pb_field_iter_next(&field));
}

TEST(RequiredFieldsV1, AReplyNeedsExactlyOneVerdict)
{
    ubisum_device_protocol_v1_Reply reply = ubisum_device_protocol_v1_Reply_init_zero;
    reply.has_v = true;
    reply.has_device_id = true;
    reply.has_batch_digest = true;
    reply.has_server_time_unix_s = true;
    EXPECT_TRUE(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Reply_msg, &reply));
    reply.has_ack_batch = true;
    EXPECT_FALSE(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Reply_msg, &reply));
    reply.has_refused_batch = true;
    EXPECT_TRUE(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Reply_msg, &reply));
}

TEST(RequiredFieldsV1, ACommandNeedsItsBody)
{
    ubisum_device_protocol_v1_Command command = ubisum_device_protocol_v1_Command_init_zero;
    command.has_cmd_seq = true;
    command.cmd_seq = 3;
    EXPECT_TRUE(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Command_msg, &command));
    command.which_body = ubisum_device_protocol_v1_Command_close_incident_tag;
    EXPECT_TRUE(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Command_msg, &command)) << "its incident_id";
    command.body.close_incident.has_incident_id = true;
    EXPECT_FALSE(RequiredFieldsV1::firstMissing(&ubisum_device_protocol_v1_Command_msg, &command));
}

