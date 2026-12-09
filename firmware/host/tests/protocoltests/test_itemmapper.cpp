// ItemMapper: the item header, each body, and the writer rule -- every
// internal special value becomes a field left unset, in one place.
#include "core/Outbox.h"
#include "core/loop/FaultRecorder.h"
#include "protocol/batch/ItemMapper.h"
#include "protocol/constants/ProtocolLimits.h"
#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <cstring>

using namespace ubisum;
using namespace ubisum::batch;

namespace {

constexpr int64_t kNoon = 1'790'000'000;
constexpr uint32_t kEpoch = 8;

class ItemMapperTest : public ::testing::Test {
protected:
    ItemMapperTest()
    {
        facts.identity = DeviceIdentity{"UB-BIKE-1", "lilygo-t-sim7080g", "0.9.6+b231", 3};
        facts.battery.restMv = 3900;
        facts.radio.rssiDbm = -71;
        std::memcpy(facts.radio.plmn, "42501", sizeof("42501"));
        facts.outbox.depth = 2;
        facts.outbox.heartbeatsEvicted = 5;
        facts.outbox.trackPointsThinned = 9;
        facts.wakeMask = static_cast<uint32_t>(WakeReason::Timer) | static_cast<uint32_t>(WakeReason::Pmu);
        source.item = &outboxItem;
        source.status = &facts;
        source.created = created(100);
        now = created(160);
        now.utc.reset();
    }

    static Moment created(uint64_t seconds, uint32_t epoch = kEpoch)
    {
        return Moment{epoch, seconds * 1'000'000, UtcTime{kNoon + static_cast<int64_t>(seconds), 40}};
    }

    bool write()
    {
        std::memset(&item, 0, sizeof(item));
        return ItemMapper::fill(source, now, item);
    }

    OutboxItem outboxItem;
    StatusFacts facts;
    ItemSource source;
    Moment now;
    ubisum_device_protocol_v1_Item item = ubisum_device_protocol_v1_Item_init_zero;
};

} // namespace

TEST_F(ItemMapperTest, Header)
{
    outboxItem.type = MessageType::Heartbeat;
    outboxItem.seq = 41;
    ASSERT_TRUE(write());
    EXPECT_TRUE(item.has_seq);
    EXPECT_EQ(item.seq, 41u);
    EXPECT_TRUE(item.has_ts_unix_s);
    EXPECT_EQ(item.ts_unix_s, kNoon + 100);
    EXPECT_TRUE(item.has_sync_age_s);
    EXPECT_EQ(item.sync_age_s, 40u);
    EXPECT_TRUE(item.has_age_ms);
    EXPECT_EQ(item.age_ms, 60'000u);
    EXPECT_FALSE(item.has_incident_id);
}

TEST_F(ItemMapperTest, NoTimeWhileTheClockIsUnknown)
{
    outboxItem.type = MessageType::Heartbeat;
    source.created.utc.reset();
    ASSERT_TRUE(write());
    EXPECT_FALSE(item.has_ts_unix_s);
    EXPECT_FALSE(item.has_sync_age_s);
}

TEST_F(ItemMapperTest, NoTimeBelowTheFloor)
{
    outboxItem.type = MessageType::Heartbeat;
    source.created.utc = UtcTime{constants::kTimeFloorUnixS - 1, 0};
    ASSERT_TRUE(write());
    EXPECT_FALSE(item.has_ts_unix_s);
    EXPECT_FALSE(item.has_sync_age_s);

    source.created.utc = UtcTime{constants::kTimeFloorUnixS, 0};
    ASSERT_TRUE(write());
    EXPECT_TRUE(item.has_ts_unix_s);
}

// Across a brownout or a software reset the epoch grows: no age, even when
// the old creation tick is larger than the current clock.
TEST_F(ItemMapperTest, NoAgeFromAnEarlierEpoch)
{
    outboxItem.type = MessageType::Heartbeat;
    source.created = created(9000, kEpoch - 1);
    ASSERT_TRUE(write());
    EXPECT_FALSE(item.has_age_ms);

    source.created = created(1, kEpoch - 1);
    ASSERT_TRUE(write());
    EXPECT_FALSE(item.has_age_ms);
}

// A deep-sleep wake keeps the epoch: the computed age, and 0 is a valid one.
TEST_F(ItemMapperTest, AgeInTheSameEpoch)
{
    outboxItem.type = MessageType::Heartbeat;
    source.created = now;
    ASSERT_TRUE(write());
    EXPECT_TRUE(item.has_age_ms);
    EXPECT_EQ(item.age_ms, 0u);
}

TEST_F(ItemMapperTest, NoSeqIsNotWritten)
{
    outboxItem.type = MessageType::Heartbeat;
    outboxItem.seq = 0;
    ASSERT_TRUE(write());
    EXPECT_FALSE(item.has_seq);
}

// The incident number by the item's type, in INCIDENT and not.
TEST_F(ItemMapperTest, IncidentIdByType)
{
    struct Case {
        MessageType type;
        State state;
        bool expected;
    };
    const Case cases[] = {
        {MessageType::Hello, State::Incident, true},           {MessageType::Hello, State::Guard, false},
        {MessageType::Heartbeat, State::Incident, true},       {MessageType::Heartbeat, State::Guard, false},
        {MessageType::BatteryDead, State::Incident, true},     {MessageType::BatteryDead, State::Check, false},
        {MessageType::IncidentStart, State::Incident, true},   {MessageType::IncidentClosed, State::Guard, true},
        {MessageType::Tamper, State::Incident, true},          {MessageType::OtaReport, State::Guard, false},
    };
    for (const Case& c : cases)
    {
        outboxItem.type = c.type;
        outboxItem.state = c.state;
        outboxItem.incidentId = 77;
        ASSERT_TRUE(write()) << messageName(c.type);
        EXPECT_EQ(item.has_incident_id, c.expected) << messageName(c.type) << " in " << static_cast<int>(c.state);
        if (c.expected)
        {
            EXPECT_EQ(item.incident_id, 77u);
        }

        outboxItem.incidentId = 0;
        ASSERT_TRUE(write());
        EXPECT_FALSE(item.has_incident_id) << "0 is no incident";
    }
}

// An evicted-HEARTBEAT count the outbox cannot keep for life (F1) is left
// out, never sent as 0.
TEST_F(ItemMapperTest, AnUnknownEvictedCountIsLeftOut)
{
    facts.outbox.heartbeatsEvicted.reset();
    outboxItem.type = MessageType::Heartbeat;
    outboxItem.state = State::Guard;
    ASSERT_TRUE(write());
    const auto& outbox = item.body.heartbeat.outbox;
    EXPECT_TRUE(outbox.has_depth);
    EXPECT_FALSE(outbox.has_heartbeats_evicted);
}

TEST_F(ItemMapperTest, Heartbeat)
{
    outboxItem.type = MessageType::Heartbeat;
    outboxItem.state = State::Guard;
    outboxItem.reasons = StateReasons::of(StateReason::Bound);
    ASSERT_TRUE(write());
    ASSERT_EQ(item.which_body, ubisum_device_protocol_v1_Item_heartbeat_tag);
    const auto& report = item.body.heartbeat;
    EXPECT_EQ(report.state, ubisum_device_protocol_v1_MachineState_MACHINE_STATE_GUARD);
    EXPECT_TRUE(report.has_movement);
    EXPECT_TRUE(report.has_power_mode);
    EXPECT_FALSE(report.has_depleted_cause);
    ASSERT_EQ(report.reasons_count, 1u);
    EXPECT_EQ(report.reasons[0], ubisum_device_protocol_v1_StateReason_STATE_REASON_BOUND);
    ASSERT_EQ(report.wake_reasons_count, 2u);
    EXPECT_EQ(report.wake_reasons[0], ubisum_device_protocol_v1_WakeReason_WAKE_REASON_TIMER);
    EXPECT_EQ(report.wake_reasons[1], ubisum_device_protocol_v1_WakeReason_WAKE_REASON_PMU);
    EXPECT_STREQ(report.identity.model, "UB-BIKE-1");
    EXPECT_STREQ(report.identity.hw_rev, "lilygo-t-sim7080g");
    EXPECT_STREQ(report.identity.fw_version, "0.9.6+b231");
    EXPECT_EQ(report.identity.config_schema, 3u);
    EXPECT_TRUE(report.has_battery);
    EXPECT_EQ(report.battery.rest_mv, 3900u);
    EXPECT_FALSE(report.battery.has_min_load_mv);
    EXPECT_TRUE(report.has_radio);
    EXPECT_EQ(report.radio.rssi_dbm, -71);
    EXPECT_STREQ(report.radio.plmn, "42501");
    EXPECT_TRUE(report.has_outbox);
    EXPECT_EQ(report.outbox.depth, 2u);
    EXPECT_EQ(report.outbox.heartbeats_evicted, 5u);
    EXPECT_FALSE(report.outbox.has_track_points_thinned) << "INCIDENT only";
    EXPECT_FALSE(report.has_position);
    EXPECT_FALSE(report.has_gnss_last_fix_age_s);
    EXPECT_EQ(report.counters_count, 0u) << "counters not read";
}

// Every counter this image measures, those at 0 included.
TEST_F(ItemMapperTest, EveryCounterEvenAtZero)
{
    outboxItem.type = MessageType::Heartbeat;
    std::array<uint32_t, kCounterCount> counters{};
    counters[static_cast<size_t>(Counter::IgnoredEvents)] = 100;
    facts.counters = counters;
    ASSERT_TRUE(write());
    const auto& report = item.body.heartbeat;
    ASSERT_EQ(report.counters_count, kCounterCount);
    EXPECT_EQ(report.counters[0].counter, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_IGNORED_EVENTS);
    EXPECT_EQ(report.counters[0].value, 100u);
    for (size_t index = 0; index < kCounterCount; ++index)
    {
        EXPECT_TRUE(report.counters[index].has_counter);
        EXPECT_TRUE(report.counters[index].has_value);
    }
}

// In INCIDENT: the thinned track points, and the position when an observation is known.
TEST_F(ItemMapperTest, HeartbeatInIncident)
{
    outboxItem.type = MessageType::Heartbeat;
    outboxItem.state = State::Incident;
    KnownLocation known;
    known.gnss = GnssObservation{1, 2, 3, created(90)};
    source.location = &known;
    ASSERT_TRUE(write());
    const auto& report = item.body.heartbeat;
    EXPECT_TRUE(report.outbox.has_track_points_thinned);
    EXPECT_EQ(report.outbox.track_points_thinned, 9u);
    EXPECT_TRUE(report.has_position);
    EXPECT_EQ(report.position.gnss.age_s, 10u);
}

// F-8: in INCIDENT with no observation known, the position is left out.
TEST_F(ItemMapperTest, NoObservationNoPosition)
{
    outboxItem.type = MessageType::Heartbeat;
    outboxItem.state = State::Incident;
    KnownLocation nothing;
    source.location = &nothing;
    ASSERT_TRUE(write());
    EXPECT_FALSE(item.body.heartbeat.has_position);
}

// Outside INCIDENT the position is not written ("Last location" is not in this image).
TEST_F(ItemMapperTest, NoPositionOutsideIncident)
{
    outboxItem.type = MessageType::Heartbeat;
    outboxItem.state = State::Guard;
    KnownLocation known;
    known.gnss = GnssObservation{1, 2, 3, created(90)};
    source.location = &known;
    ASSERT_TRUE(write());
    EXPECT_FALSE(item.body.heartbeat.has_position);
}

TEST_F(ItemMapperTest, UnknownFactsAreNotWritten)
{
    outboxItem.type = MessageType::Heartbeat;
    facts = StatusFacts{};
    ASSERT_TRUE(write());
    const auto& report = item.body.heartbeat;
    EXPECT_FALSE(report.has_battery);
    EXPECT_FALSE(report.has_radio);
    EXPECT_FALSE(report.identity.has_model);
    EXPECT_FALSE(report.identity.has_config_schema);
    EXPECT_EQ(report.wake_reasons_count, 0u);
}

// A text longer than its bound is left unset, never cut.
TEST_F(ItemMapperTest, ATooLongTextIsNotWritten)
{
    outboxItem.type = MessageType::Heartbeat;
    facts.identity.model = "UB-BIKE-1-TOO-LONG";  // 18 bytes, the bound is 16.
    facts.identity.fwVersion = "1.4.2-rc.1+20261113.a1b2c3d";  // 27 bytes: fits 32.
    ASSERT_TRUE(write());
    EXPECT_FALSE(item.body.heartbeat.identity.has_model);
    EXPECT_TRUE(item.body.heartbeat.identity.has_fw_version);
}

TEST_F(ItemMapperTest, BatteryDeadCarriesTheDepletedCause)
{
    outboxItem.type = MessageType::BatteryDead;
    outboxItem.powerMode = PowerMode::Depleted;
    outboxItem.depletedCause = DepletedCause::Reserve;
    ASSERT_TRUE(write());
    ASSERT_EQ(item.which_body, ubisum_device_protocol_v1_Item_battery_dead_tag);
    EXPECT_TRUE(item.body.battery_dead.has_depleted_cause);
    EXPECT_EQ(item.body.battery_dead.depleted_cause, ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_RESERVE);
}

// DepletedCause::None means "not set": never written, even where the cause belongs.
TEST_F(ItemMapperTest, DepletedCauseNoneIsNotWritten)
{
    outboxItem.type = MessageType::BatteryDead;
    outboxItem.powerMode = PowerMode::Depleted;
    outboxItem.depletedCause = DepletedCause::None;
    ASSERT_TRUE(write());
    EXPECT_FALSE(item.body.battery_dead.has_depleted_cause);
}

TEST_F(ItemMapperTest, HelloReset)
{
    outboxItem.type = MessageType::Hello;
    outboxItem.helloReason = HelloReason::Reset;
    outboxItem.resetReason = ResetReason::Brownout;
    ASSERT_TRUE(write());
    ASSERT_EQ(item.which_body, ubisum_device_protocol_v1_Item_hello_tag);
    const auto& hello = item.body.hello;
    EXPECT_TRUE(hello.has_report);
    EXPECT_EQ(hello.reason, ubisum_device_protocol_v1_HelloReason_HELLO_REASON_RESET);
    EXPECT_TRUE(hello.has_reset_reason);
    EXPECT_EQ(hello.reset_reason, ubisum_device_protocol_v1_ResetReason_RESET_REASON_BROWNOUT);
    EXPECT_EQ(hello.last_crash_reasons_count, 0u);
}

TEST_F(ItemMapperTest, HelloBindingHasNoResetReason)
{
    outboxItem.type = MessageType::Hello;
    outboxItem.helloReason = HelloReason::Binding;
    ASSERT_TRUE(write());
    EXPECT_EQ(item.body.hello.reason, ubisum_device_protocol_v1_HelloReason_HELLO_REASON_BINDING);
    EXPECT_FALSE(item.body.hello.has_reset_reason);
}

TEST_F(ItemMapperTest, HelloRecoveredCarriesTheCauseLeft)
{
    outboxItem.type = MessageType::Hello;
    outboxItem.helloReason = HelloReason::Recovered;
    outboxItem.powerMode = PowerMode::Normal;
    outboxItem.depletedCause = DepletedCause::Brownouts;
    ASSERT_TRUE(write());
    EXPECT_TRUE(item.body.hello.report.has_depleted_cause);
    EXPECT_EQ(item.body.hello.report.depleted_cause, ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_BROWNOUTS);
}

TEST_F(ItemMapperTest, HelloSafeModeCarriesTheLastCrashes)
{
    const ResetReason crashes[] = {ResetReason::Panic, ResetReason::Watchdog, ResetReason::Panic};
    facts.lastCrashReasons = crashes;
    outboxItem.type = MessageType::Hello;
    outboxItem.helloReason = HelloReason::SafeMode;
    ASSERT_TRUE(write());
    const auto& hello = item.body.hello;
    EXPECT_FALSE(hello.has_reset_reason);
    ASSERT_EQ(hello.last_crash_reasons_count, 3u);
    EXPECT_EQ(hello.last_crash_reasons[1], ubisum_device_protocol_v1_ResetReason_RESET_REASON_WATCHDOG);

    outboxItem.helloReason = HelloReason::Reset;
    ASSERT_TRUE(write());
    EXPECT_EQ(item.body.hello.last_crash_reasons_count, 0u) << "SAFE_MODE only";
}

TEST_F(ItemMapperTest, AStatusReportNeedsItsFacts)
{
    source.status = nullptr;
    for (MessageType type : {MessageType::Hello, MessageType::Heartbeat, MessageType::BatteryDead})
    {
        outboxItem.type = type;
        EXPECT_FALSE(write()) << messageName(type);
    }
}

TEST_F(ItemMapperTest, IncidentStart)
{
    outboxItem.type = MessageType::IncidentStart;
    outboxItem.state = State::Incident;
    outboxItem.incidentId = 140;
    outboxItem.reasons = StateReasons::of(StateReason::NoKey);
    outboxItem.reasons.add(StateReason::TamperA);
    outboxItem.movementConfirmed = true;
    outboxItem.keySeenAgoS = 3600;
    KnownLocation known;
    known.gnss = GnssObservation{1, 2, 3, created(40)};
    source.location = &known;
    ASSERT_TRUE(write());
    ASSERT_EQ(item.which_body, ubisum_device_protocol_v1_Item_incident_start_tag);
    const auto& start = item.body.incident_start;
    ASSERT_EQ(start.reasons_count, 2u);
    EXPECT_EQ(start.reasons[0], ubisum_device_protocol_v1_StateReason_STATE_REASON_NO_KEY);
    EXPECT_EQ(start.reasons[1], ubisum_device_protocol_v1_StateReason_STATE_REASON_TAMPER_A);
    EXPECT_TRUE(start.has_last_known_position);
    EXPECT_EQ(start.last_known_position.gnss.age_s, 60u);
    EXPECT_TRUE(start.has_battery);
    EXPECT_TRUE(start.movement_confirmed);
    EXPECT_TRUE(start.has_key_seen_ago_s);
    EXPECT_EQ(start.key_seen_ago_s, 3600u);
    EXPECT_EQ(item.incident_id, 140u);
}

TEST_F(ItemMapperTest, KeySeenUnknownIsNotWritten)
{
    outboxItem.type = MessageType::IncidentStart;
    outboxItem.keySeenAgoS = kKeySeenUnknown;
    ASSERT_TRUE(write());
    EXPECT_FALSE(item.body.incident_start.has_key_seen_ago_s);
    EXPECT_FALSE(item.body.incident_start.has_last_known_position);
}

TEST_F(ItemMapperTest, IncidentClosedByKey)
{
    outboxItem.type = MessageType::IncidentClosed;
    outboxItem.closeReason = StateReason::Token;
    outboxItem.keyId = 3;
    outboxItem.movementDurationMs = 1234;
    ASSERT_TRUE(write());
    const auto& closed = item.body.incident_closed;
    EXPECT_EQ(closed.close_reason, ubisum_device_protocol_v1_StateReason_STATE_REASON_TOKEN);
    EXPECT_TRUE(closed.has_key_id);
    EXPECT_EQ(closed.key_id, 3u);
    EXPECT_FALSE(closed.has_movement_duration_ms) << "SHORT_MOVEMENT only";
    EXPECT_TRUE(closed.has_track_points_thinned);
}

TEST_F(ItemMapperTest, IncidentClosedAsAShortMovement)
{
    outboxItem.type = MessageType::IncidentClosed;
    outboxItem.closeReason = StateReason::ShortMovement;
    outboxItem.keyId = 3;
    outboxItem.movementDurationMs = 1234;
    ASSERT_TRUE(write());
    const auto& closed = item.body.incident_closed;
    EXPECT_FALSE(closed.has_key_id) << "TOKEN or PHONE only";
    EXPECT_TRUE(closed.has_movement_duration_ms);
    EXPECT_EQ(closed.movement_duration_ms, 1234u);
}

TEST_F(ItemMapperTest, TamperAndOtaReport)
{
    outboxItem.type = MessageType::Tamper;
    outboxItem.antenna = Antenna::B;
    ASSERT_TRUE(write());
    EXPECT_EQ(item.body.tamper.antenna, ubisum_device_protocol_v1_Antenna_ANTENNA_LTE_B);

    outboxItem.type = MessageType::OtaReport;
    outboxItem.ota = OtaOutcome::NoProgress;
    ASSERT_TRUE(write());
    EXPECT_EQ(item.body.ota_report.outcome, ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_NO_PROGRESS);
}

TEST_F(ItemMapperTest, FaultReport)
{
    FaultReportSnapshot snapshot;
    snapshot.recordId = 12;
    snapshot.rowCount = 2;
    snapshot.rows[0] = FaultRow{5, FaultKind::OperationTimeout, FaultRowState::Frozen, static_cast<uint16_t>(OperationKind::GnssFix), 3, {}};
    snapshot.rows[1] = FaultRow{6, FaultKind::StorageWriteFailed, FaultRowState::Frozen, 0xFFFF, 1, {}};
    snapshot.accumulatorsId = 7;
    snapshot.accumulators.overflowCount = 2;
    snapshot.degradedMaskId = 8;
    snapshot.degradedMask = (1u << static_cast<unsigned>(OperationKind::GnssFix)) | kOtherDegradingOverflowBit;
    FaultReportFacts report{&snapshot, BreadcrumbAtReset{0, 1, 0, 0}, State::Guard, Movement::Stopped, PowerMode::Normal, "0.9.6"};
    source.faultReport = &report;
    outboxItem.type = MessageType::FaultReport;
    outboxItem.state = State::Incident;
    outboxItem.incidentId = 77;
    ASSERT_TRUE(write());
    ASSERT_EQ(item.which_body, ubisum_device_protocol_v1_Item_fault_report_tag);
    EXPECT_FALSE(item.has_incident_id) << "never in a fault report";
    const auto& body = item.body.fault_report;
    EXPECT_EQ(body.record_id, 12u);
    ASSERT_EQ(body.rows_count, 2u);
    EXPECT_EQ(body.rows[0].fault_id, 5u);
    EXPECT_EQ(body.rows[0].kind, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_OPERATION_TIMEOUT);
    EXPECT_EQ(body.rows[0].count, 3u);
    EXPECT_EQ(body.rows[0].which_detail, ubisum_device_protocol_v1_FaultRow_operation_tag);
    EXPECT_EQ(body.rows[0].detail.operation, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_GNSS_FIX);
    EXPECT_EQ(body.rows[1].detail.platform_error, -1);
    EXPECT_TRUE(body.has_accumulators);
    EXPECT_EQ(body.accumulators.fault_id, 7u);
    EXPECT_EQ(body.accumulators.overflow_count, 2u);
    EXPECT_TRUE(body.has_degraded);
    EXPECT_EQ(body.degraded.fault_id, 8u);
    ASSERT_EQ(body.degraded.services_count, 1u);
    EXPECT_EQ(body.degraded.services[0], ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_GNSS_FIX);
    EXPECT_TRUE(body.degraded.other_degrading);
    EXPECT_TRUE(body.has_breadcrumb);
    EXPECT_EQ(body.breadcrumb.state, ubisum_device_protocol_v1_MachineState_MACHINE_STATE_GUARD);
    EXPECT_TRUE(body.has_state);
    EXPECT_STREQ(body.fw_version, "0.9.6");
}

// A crumb naming a value this image does not know is left out whole.
TEST_F(ItemMapperTest, AnUnknownBreadcrumbIsLeftOut)
{
    FaultReportSnapshot snapshot;
    snapshot.recordId = 12;
    snapshot.rowCount = 1;
    snapshot.rows[0] = FaultRow{5, FaultKind::SafeMode, FaultRowState::Frozen, 3, 1, {}};
    FaultReportFacts report{&snapshot, BreadcrumbAtReset{0, 99, 0, 0}, State::Guard, Movement::Stopped, PowerMode::Normal, "0.9.6"};
    source.faultReport = &report;
    outboxItem.type = MessageType::FaultReport;
    ASSERT_TRUE(write());
    EXPECT_FALSE(item.body.fault_report.has_breadcrumb);
}

TEST_F(ItemMapperTest, AnEmptyFaultReportIsNotWritten)
{
    FaultReportSnapshot snapshot;
    FaultReportFacts report{&snapshot, std::nullopt, State::Guard, Movement::Stopped, PowerMode::Normal, "0.9.6"};
    outboxItem.type = MessageType::FaultReport;
    EXPECT_FALSE(write()) << "no content given";
    source.faultReport = &report;
    EXPECT_FALSE(write()) << "nothing to report";
}
