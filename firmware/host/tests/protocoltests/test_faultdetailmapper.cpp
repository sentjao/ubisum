// The mappers of a fault row's detail, both ways, and FaultDetailMapper: the
// 16-bit detail of each kind as the wire's typed branch, or no branch for a
// detail this image does not know.
#include "MapperChecks.h"
#include "core/Event.h"
#include "core/ResetReason.h"
#include "core/loop/FaultDetail.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/OperationKind.h"
#include "protocol/mapping/AwakeLimitCauseMapper.h"
#include "protocol/mapping/ContractIdMapper.h"
#include "protocol/mapping/FaultDetailMapper.h"
#include "protocol/mapping/MachineStateMapper.h"
#include "protocol/mapping/MovementMapper.h"
#include "protocol/mapping/PowerModeMapper.h"
#include "protocol/mapping/SnapshotFieldMapper.h"
#include "protocol/mapping/StateMachineErrorKindMapper.h"
#include "protocol/mapping/TimerEntryMapper.h"
#include <gtest/gtest.h>
#include <array>
#include <cstddef>
#include <utility>

using namespace ubisum;
using namespace ubisum::mapping;
using namespace ubisum::tests;

// Which contract between components was broken, on the wire. The firmware calls it ContractViolationKind; the wire keeps the name ContractId.
TEST(DetailMappers, ContractId) {
    constexpr std::array<std::pair<ContractViolationKind, ubisum_device_protocol_v1_ContractId>, 6> table{{
        {ContractViolationKind::DoubleRegistration, ubisum_device_protocol_v1_ContractId_CONTRACT_ID_DOUBLE_REGISTRATION},
        {ContractViolationKind::RegistrationAfterLoopStart, ubisum_device_protocol_v1_ContractId_CONTRACT_ID_REGISTRATION_AFTER_LOOP_START},
        {ContractViolationKind::ArmOutsideLoopOrBusy, ubisum_device_protocol_v1_ContractId_CONTRACT_ID_ARM_OUTSIDE_LOOP_OR_BUSY},
        {ContractViolationKind::DestroyedAfterLoopStart, ubisum_device_protocol_v1_ContractId_CONTRACT_ID_DESTROYED_AFTER_LOOP_START},
        {ContractViolationKind::CommandInDepleted, ubisum_device_protocol_v1_ContractId_CONTRACT_ID_COMMAND_IN_DEPLETED},
        {ContractViolationKind::BeginWhileBusy, ubisum_device_protocol_v1_ContractId_CONTRACT_ID_BEGIN_WHILE_BUSY}
    }};
    static_assert(table.size() == kContractViolationKindCount, "every internal value is in the table");
    expectBothWays<ContractIdMapper>(table);
    expectUnknownReadAsNothing<ContractIdMapper, ubisum_device_protocol_v1_ContractId>();
}

// Which of its own invariants the machine broke, on the wire.
TEST(DetailMappers, StateMachineErrorKind) {
    constexpr std::array<std::pair<StateMachineErrorKind, ubisum_device_protocol_v1_StateMachineErrorKind>, 2> table{{
        {StateMachineErrorKind::InvalidAxisPair, ubisum_device_protocol_v1_StateMachineErrorKind_STATE_MACHINE_ERROR_KIND_INVALID_AXIS_PAIR},
        {StateMachineErrorKind::TransitionToSameState, ubisum_device_protocol_v1_StateMachineErrorKind_STATE_MACHINE_ERROR_KIND_TRANSITION_TO_SAME_STATE}
    }};
    static_assert(table.size() == kStateMachineErrorKindCount, "every internal value is in the table");
    expectBothWays<StateMachineErrorKindMapper>(table);
    expectUnknownReadAsNothing<StateMachineErrorKindMapper, ubisum_device_protocol_v1_StateMachineErrorKind>();
}

// One field of the machine snapshot on the wire: a bit of the SnapshotPartial detail.
TEST(DetailMappers, SnapshotField) {
    constexpr std::array<std::pair<SnapshotField, ubisum_device_protocol_v1_SnapshotField>, 10> table{{
        {SnapshotField::State, ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_STATE},
        {SnapshotField::Movement, ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_MOVEMENT},
        {SnapshotField::PowerMode, ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_POWER_MODE},
        {SnapshotField::Reasons, ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_REASONS},
        {SnapshotField::PrimaryReason, ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_PRIMARY_REASON},
        {SnapshotField::IncidentId, ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_INCIDENT_ID},
        {SnapshotField::MovementConfirmed, ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_MOVEMENT_CONFIRMED},
        {SnapshotField::IncidentTxStep, ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_INCIDENT_TX_STEP},
        {SnapshotField::DepletedCause, ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_DEPLETED_CAUSE},
        {SnapshotField::LastCmdSeq, ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_LAST_CMD_SEQ}
    }};
    static_assert(table.size() == kSnapshotFieldCount, "every internal value is in the table");
    expectBothWays<SnapshotFieldMapper>(table);
    expectUnknownReadAsNothing<SnapshotFieldMapper, ubisum_device_protocol_v1_SnapshotField>();
}

// The forced-sleep causes that are an awake limit; the other two have no wire value.
TEST(DetailMappers, AwakeLimitCause) {
    constexpr std::array<std::pair<ForcedCause, ubisum_device_protocol_v1_AwakeLimitCause>, 3> table{{
        {ForcedCause::IdleLimit, ubisum_device_protocol_v1_AwakeLimitCause_AWAKE_LIMIT_CAUSE_IDLE},
        {ForcedCause::AwakeInPositionLimit, ubisum_device_protocol_v1_AwakeLimitCause_AWAKE_LIMIT_CAUSE_AWAKE_IN_POSITION},
        {ForcedCause::StateDurationLimit, ubisum_device_protocol_v1_AwakeLimitCause_AWAKE_LIMIT_CAUSE_STATE_DURATION}
    }};
    for (const auto& [internal, onWire] : table)
    {
        EXPECT_EQ(AwakeLimitCauseMapper::toWire(internal), onWire);
        EXPECT_EQ(AwakeLimitCauseMapper::fromWire(onWire), internal);
    }
    EXPECT_EQ(AwakeLimitCauseMapper::toWire(ForcedCause::None), std::nullopt);
    EXPECT_EQ(AwakeLimitCauseMapper::toWire(ForcedCause::OperationStuck), std::nullopt);
    expectUnknownReadAsNothing<AwakeLimitCauseMapper, ubisum_device_protocol_v1_AwakeLimitCause>();
}

// Every entry of the timer table by its index: the machine's timers, then the services' jobs.
TEST(DetailMappers, TimerEntry) {
    constexpr std::array<std::pair<TimerEntryId, ubisum_device_protocol_v1_TimerEntry>, 13> table{{
        {entryId(TimerType::CheckLimit), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_CHECK_LIMIT},
        {entryId(TimerType::TripRecheck), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_TRIP_RECHECK},
        {entryId(TimerType::Autosleep), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_AUTOSLEEP},
        {entryId(TimerType::ParkingFix), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_PARKING_FIX},
        {entryId(TimerType::Heartbeat), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_HEARTBEAT},
        {entryId(TimerType::Gnss), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_GNSS},
        {entryId(TimerType::IncidentTx), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_INCIDENT_TX},
        {entryId(TimerType::Still), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_STILL},
        {entryId(TimerType::MovementConfirm), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_MOVEMENT_CONFIRM},
        {entryId(TimerType::OtaTimeout), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_OTA_TIMEOUT},
        {entryId(TimerType::FaultReport), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_FAULT_REPORT},
        {entryId(ServiceTimer::BatteryCheck), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_BATTERY_CHECK},
        {entryId(ServiceTimer::SessionRetry), ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_SESSION_RETRY}
    }};
    static_assert(table.size() == kTimerEntryCount, "every entry of the table is in the test");
    for (const auto& [id, onWire] : table)
    {
        EXPECT_EQ(TimerEntryMapper::toWire(id), onWire) << "entry " << int(id);
        EXPECT_EQ(TimerEntryMapper::fromWire(onWire), id) << "wire " << int(onWire);
    }
    EXPECT_EQ(TimerEntryMapper::toWire(static_cast<TimerEntryId>(kTimerEntryCount)), std::nullopt);
    expectUnknownReadAsNothing<TimerEntryMapper, ubisum_device_protocol_v1_TimerEntry>();
}

// The SnapshotPartial mask as the list, in the enum's order; unknown bits skipped; nothing left, no list.
TEST(DetailMappers, SnapshotFieldList) {
    ubisum_device_protocol_v1_SnapshotFields fields{};
    const uint16_t mask = (1u << static_cast<unsigned>(SnapshotField::LastCmdSeq)) |
                          (1u << static_cast<unsigned>(SnapshotField::State)) |
                          (1u << static_cast<unsigned>(SnapshotField::IncidentId)) | 0x8000;
    ASSERT_TRUE(SnapshotFieldMapper::toWireList(mask, fields));
    ASSERT_EQ(fields.fields_count, 3);
    EXPECT_EQ(fields.fields[0], ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_STATE);
    EXPECT_EQ(fields.fields[1], ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_INCIDENT_ID);
    EXPECT_EQ(fields.fields[2], ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_LAST_CMD_SEQ);
    EXPECT_FALSE(SnapshotFieldMapper::toWireList(0, fields));
    EXPECT_EQ(fields.fields_count, 0);
    EXPECT_FALSE(SnapshotFieldMapper::toWireList(0x8000, fields));
}

namespace {

ubisum_device_protocol_v1_FaultRow rowOf(FaultKind kind, uint16_t detail)
{
    ubisum_device_protocol_v1_FaultRow row = ubisum_device_protocol_v1_FaultRow_init_zero;
    row.which_detail = 99;  // proves fill() clears it when it sets no branch
    FaultDetailMapper::fill(kind, detail, row);
    return row;
}

} // namespace

// The internal number is mapped, never sent raw: GnssFix is 4 inside, OPERATION_KIND_GNSS_FIX on the wire.
TEST(FaultDetailMapper, OperationIsMappedNotRaw) {
    const auto row = rowOf(FaultKind::OperationTimeout, static_cast<uint16_t>(OperationKind::GnssFix));
    ASSERT_EQ(row.which_detail, ubisum_device_protocol_v1_FaultRow_operation_tag);
    EXPECT_EQ(row.detail.operation, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_GNSS_FIX);
    const auto degraded = rowOf(FaultKind::ServiceDegraded, static_cast<uint16_t>(OperationKind::ModemAttach));
    ASSERT_EQ(degraded.which_detail, ubisum_device_protocol_v1_FaultRow_operation_tag);
    EXPECT_EQ(degraded.detail.operation, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MODEM_ATTACH);
}

// All 108 awake-limit details: the four names on the wire, and back to the same detail.
TEST(FaultDetailMapper, EveryAwakeLimitDetail) {
    for (uint16_t detail = 0; detail < kAwakeLimitDetails; ++detail)
    {
        const auto row = rowOf(FaultKind::AwakeLimit, detail);
        ASSERT_EQ(row.which_detail, ubisum_device_protocol_v1_FaultRow_awake_limit_tag) << detail;
        const auto& limit = row.detail.awake_limit;
        ASSERT_TRUE(limit.has_cause && limit.has_state && limit.has_movement && limit.has_power_mode) << detail;
        const auto cause = AwakeLimitCauseMapper::fromWire(limit.cause);
        const auto state = MachineStateMapper::fromWire(limit.state);
        const auto movement = MovementMapper::fromWire(limit.movement);
        const auto power = PowerModeMapper::fromWire(limit.power_mode);
        ASSERT_TRUE(cause && state && movement && power) << detail;
        EXPECT_EQ(awakeLimitDetail(*cause, *state, *movement, *power), detail);
    }
}

// The spec's example: 26 is the state-duration limit in CHECK, moving, normal power.
TEST(FaultDetailMapper, AwakeLimitExample) {
    const auto row = rowOf(FaultKind::AwakeLimit, 26);
    ASSERT_EQ(row.which_detail, ubisum_device_protocol_v1_FaultRow_awake_limit_tag);
    EXPECT_EQ(row.detail.awake_limit.cause, ubisum_device_protocol_v1_AwakeLimitCause_AWAKE_LIMIT_CAUSE_STATE_DURATION);
    EXPECT_EQ(row.detail.awake_limit.state, ubisum_device_protocol_v1_MachineState_MACHINE_STATE_CHECK);
    EXPECT_EQ(row.detail.awake_limit.movement, ubisum_device_protocol_v1_Movement_MOVEMENT_MOVING);
    EXPECT_EQ(row.detail.awake_limit.power_mode, ubisum_device_protocol_v1_PowerMode_POWER_MODE_NORMAL);
}

// An error code goes back to signed: ESP_FAIL kept as 0xFFFF is -1; an NVS code stays itself.
TEST(FaultDetailMapper, PlatformErrorIsSigned) {
    for (FaultKind kind : {FaultKind::StorageReadFailed, FaultKind::StorageWriteFailed, FaultKind::SnapshotLost,
                           FaultKind::SnapshotNotWritten})
    {
        const auto fail = rowOf(kind, 0xFFFF);
        ASSERT_EQ(fail.which_detail, ubisum_device_protocol_v1_FaultRow_platform_error_tag) << faultName(kind);
        EXPECT_EQ(fail.detail.platform_error, -1);
        const auto nvs = rowOf(kind, 0x1105);
        ASSERT_EQ(nvs.which_detail, ubisum_device_protocol_v1_FaultRow_platform_error_tag);
        EXPECT_EQ(nvs.detail.platform_error, 4357);
    }
}

// The fault-loop count is a number: 0xFFFF is 65 535, not "not set".
TEST(FaultDetailMapper, SafeModeCount) {
    const auto three = rowOf(FaultKind::SafeMode, 3);
    ASSERT_EQ(three.which_detail, ubisum_device_protocol_v1_FaultRow_faults_in_row_tag);
    EXPECT_EQ(three.detail.faults_in_row, 3u);
    const auto most = rowOf(FaultKind::SafeMode, 0xFFFF);
    ASSERT_EQ(most.which_detail, ubisum_device_protocol_v1_FaultRow_faults_in_row_tag);
    EXPECT_EQ(most.detail.faults_in_row, 65535u);
}

// A valid detail of every kind with an enum or an index gives its branch with the mapped value.
TEST(FaultDetailMapper, EnumBranches) {
    const auto source = rowOf(FaultKind::SourceLimit, static_cast<uint16_t>(EventType::TamperB));
    ASSERT_EQ(source.which_detail, ubisum_device_protocol_v1_FaultRow_source_event_tag);
    EXPECT_EQ(source.detail.source_event, ubisum_device_protocol_v1_EventType_EVENT_TYPE_TAMPER_B);

    for (FaultKind kind : {FaultKind::WatchdogReset, FaultKind::PanicReset})
    {
        const auto reset = rowOf(kind, static_cast<uint16_t>(ResetReason::Brownout));
        ASSERT_EQ(reset.which_detail, ubisum_device_protocol_v1_FaultRow_reset_reason_tag);
        EXPECT_EQ(reset.detail.reset_reason, ubisum_device_protocol_v1_ResetReason_RESET_REASON_BROWNOUT);
    }

    const auto stale = rowOf(FaultKind::StaleTimerEntry, entryId(ServiceTimer::BatteryCheck));
    ASSERT_EQ(stale.which_detail, ubisum_device_protocol_v1_FaultRow_timer_entry_tag);
    EXPECT_EQ(stale.detail.timer_entry, ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_BATTERY_CHECK);

    const auto contract = rowOf(FaultKind::ContractViolation,
                                static_cast<uint16_t>(ContractViolationKind::BeginWhileBusy));
    ASSERT_EQ(contract.which_detail, ubisum_device_protocol_v1_FaultRow_contract_tag);
    EXPECT_EQ(contract.detail.contract, ubisum_device_protocol_v1_ContractId_CONTRACT_ID_BEGIN_WHILE_BUSY);

    const auto machine = rowOf(FaultKind::StateMachineError,
                               static_cast<uint16_t>(StateMachineErrorKind::TransitionToSameState));
    ASSERT_EQ(machine.which_detail, ubisum_device_protocol_v1_FaultRow_state_machine_error_tag);
    EXPECT_EQ(machine.detail.state_machine_error,
              ubisum_device_protocol_v1_StateMachineErrorKind_STATE_MACHINE_ERROR_KIND_TRANSITION_TO_SAME_STATE);

    const auto partial = rowOf(FaultKind::SnapshotPartial, 1u << static_cast<unsigned>(SnapshotField::Reasons));
    ASSERT_EQ(partial.which_detail, ubisum_device_protocol_v1_FaultRow_snapshot_fields_tag);
    ASSERT_EQ(partial.detail.snapshot_fields.fields_count, 1);
    EXPECT_EQ(partial.detail.snapshot_fields.fields[0], ubisum_device_protocol_v1_SnapshotField_SNAPSHOT_FIELD_REASONS);
}

// A detail this image does not know: no branch for an enum or an index kind,
// none for an empty snapshot mask; past the enum's end too, never a wrapped value.
TEST(FaultDetailMapper, UnknownDetailGivesNoBranch) {
    for (FaultKind kind : {FaultKind::SourceLimit, FaultKind::OperationTimeout, FaultKind::ServiceDegraded,
                           FaultKind::WatchdogReset, FaultKind::PanicReset, FaultKind::AwakeLimit,
                           FaultKind::StaleTimerEntry, FaultKind::ContractViolation, FaultKind::StateMachineError})
    {
        EXPECT_EQ(rowOf(kind, kDetailNotSet).which_detail, 0) << faultName(kind);
    }
    EXPECT_EQ(rowOf(FaultKind::SourceLimit, static_cast<uint16_t>(kEventTypeCount)).which_detail, 0);
    EXPECT_EQ(rowOf(FaultKind::SourceLimit, 0x0100 + static_cast<uint16_t>(EventType::TamperA)).which_detail, 0);
    EXPECT_EQ(rowOf(FaultKind::AwakeLimit, static_cast<uint16_t>(kAwakeLimitDetails)).which_detail, 0);
    EXPECT_EQ(rowOf(FaultKind::StaleTimerEntry, static_cast<uint16_t>(kTimerEntryCount)).which_detail, 0);
    EXPECT_EQ(rowOf(FaultKind::SnapshotPartial, 0).which_detail, 0);
}
