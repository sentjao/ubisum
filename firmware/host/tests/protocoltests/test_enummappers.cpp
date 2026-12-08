// The protocol's enum mappers, both ways: every internal value to its wire
// value and back; 0 (UNSPECIFIED) and a number this firmware does not know
// read as unknown, and the writer side never produces UNSPECIFIED.
#include "protocol/mapping/MachineStateMapper.h"
#include "protocol/mapping/MovementMapper.h"
#include "protocol/mapping/PowerModeMapper.h"
#include "protocol/mapping/StateReasonMapper.h"
#include "protocol/mapping/ResetReasonMapper.h"
#include "protocol/mapping/HelloReasonMapper.h"
#include "protocol/mapping/OtaOutcomeMapper.h"
#include "protocol/mapping/AntennaMapper.h"
#include "protocol/mapping/CounterMapper.h"
#include "protocol/mapping/DepletedCauseMapper.h"
#include "protocol/mapping/NackReasonMapper.h"
#include "protocol/mapping/InvalidReasonMapper.h"
#include "protocol/mapping/EventTypeMapper.h"
#include "protocol/mapping/FaultKindMapper.h"
#include "protocol/mapping/OperationKindMapper.h"
#include "protocol/mapping/WakeReasonMapper.h"
#include "core/loop/FaultDetail.h"
#include <gtest/gtest.h>
#include <array>
#include <cstddef>
#include <utility>

using namespace ubisum;
using namespace ubisum::mapping;

namespace {

template <typename Mapper, typename Table>
void expectBothWays(const Table& table)
{
    for (const auto& [internal, onWire] : table)
    {
        EXPECT_EQ(Mapper::toWire(internal), onWire) << "internal " << static_cast<int>(internal);
        EXPECT_NE(static_cast<int>(Mapper::toWire(internal)), 0) << "UNSPECIFIED written";
        EXPECT_EQ(Mapper::fromWire(onWire), internal) << "wire " << static_cast<int>(onWire);
    }
}

template <typename Mapper, typename Wire>
void expectUnknownReadAsNothing()
{
    EXPECT_EQ(Mapper::fromWire(static_cast<Wire>(0)), std::nullopt) << "UNSPECIFIED";
    EXPECT_EQ(Mapper::fromWire(static_cast<Wire>(999)), std::nullopt) << "a number this firmware does not know";
}

} // namespace

// The machine's state on the wire.
TEST(EnumMappers, MachineState) {
    constexpr std::array<std::pair<State, ubisum_device_protocol_v1_MachineState>, 6> table{{
        {State::Setup, ubisum_device_protocol_v1_MachineState_MACHINE_STATE_SETUP},
        {State::Guard, ubisum_device_protocol_v1_MachineState_MACHINE_STATE_GUARD},
        {State::Check, ubisum_device_protocol_v1_MachineState_MACHINE_STATE_CHECK},
        {State::Trip, ubisum_device_protocol_v1_MachineState_MACHINE_STATE_TRIP},
        {State::Incident, ubisum_device_protocol_v1_MachineState_MACHINE_STATE_INCIDENT},
        {State::Service, ubisum_device_protocol_v1_MachineState_MACHINE_STATE_SERVICE}
    }};
    static_assert(table.size() == kStates, "every internal value is in the table");
    expectBothWays<MachineStateMapper>(table);
    expectUnknownReadAsNothing<MachineStateMapper, ubisum_device_protocol_v1_MachineState>();
}

// The machine's movement axis on the wire.
TEST(EnumMappers, Movement) {
    constexpr std::array<std::pair<Movement, ubisum_device_protocol_v1_Movement>, 3> table{{
        {Movement::Stopped, ubisum_device_protocol_v1_Movement_MOVEMENT_STOPPED},
        {Movement::Moving, ubisum_device_protocol_v1_Movement_MOVEMENT_MOVING},
        {Movement::Stopped1Min, ubisum_device_protocol_v1_Movement_MOVEMENT_STOPPED_1_MIN}
    }};
    static_assert(table.size() == kMovements, "every internal value is in the table");
    expectBothWays<MovementMapper>(table);
    expectUnknownReadAsNothing<MovementMapper, ubisum_device_protocol_v1_Movement>();
}

// The machine's power mode on the wire.
TEST(EnumMappers, PowerMode) {
    constexpr std::array<std::pair<PowerMode, ubisum_device_protocol_v1_PowerMode>, 2> table{{
        {PowerMode::Normal, ubisum_device_protocol_v1_PowerMode_POWER_MODE_NORMAL},
        {PowerMode::Depleted, ubisum_device_protocol_v1_PowerMode_POWER_MODE_DEPLETED}
    }};
    static_assert(table.size() == kPowerModes, "every internal value is in the table");
    expectBothWays<PowerModeMapper>(table);
    expectUnknownReadAsNothing<PowerModeMapper, ubisum_device_protocol_v1_PowerMode>();
}

// The reasons of the machine's states on the wire.
TEST(EnumMappers, StateReason) {
    constexpr std::array<std::pair<StateReason, ubisum_device_protocol_v1_StateReason>, 19> table{{
        {StateReason::Unbound, ubisum_device_protocol_v1_StateReason_STATE_REASON_UNBOUND},
        {StateReason::Bound, ubisum_device_protocol_v1_StateReason_STATE_REASON_BOUND},
        {StateReason::Boot, ubisum_device_protocol_v1_StateReason_STATE_REASON_BOOT},
        {StateReason::TripEnded, ubisum_device_protocol_v1_StateReason_STATE_REASON_TRIP_ENDED},
        {StateReason::ShortMovement, ubisum_device_protocol_v1_StateReason_STATE_REASON_SHORT_MOVEMENT},
        {StateReason::ClosedByOwner, ubisum_device_protocol_v1_StateReason_STATE_REASON_CLOSED_BY_OWNER},
        {StateReason::OtaFailed, ubisum_device_protocol_v1_StateReason_STATE_REASON_OTA_FAILED},
        {StateReason::Charged, ubisum_device_protocol_v1_StateReason_STATE_REASON_CHARGED},
        {StateReason::Motion, ubisum_device_protocol_v1_StateReason_STATE_REASON_MOTION},
        {StateReason::TripRecheck, ubisum_device_protocol_v1_StateReason_STATE_REASON_TRIP_RECHECK},
        {StateReason::Token, ubisum_device_protocol_v1_StateReason_STATE_REASON_TOKEN},
        {StateReason::Phone, ubisum_device_protocol_v1_StateReason_STATE_REASON_PHONE},
        {StateReason::NoKey, ubisum_device_protocol_v1_StateReason_STATE_REASON_NO_KEY},
        {StateReason::Unverifiable, ubisum_device_protocol_v1_StateReason_STATE_REASON_UNVERIFIABLE},
        {StateReason::TamperA, ubisum_device_protocol_v1_StateReason_STATE_REASON_TAMPER_A},
        {StateReason::TamperB, ubisum_device_protocol_v1_StateReason_STATE_REASON_TAMPER_B},
        {StateReason::Stolen, ubisum_device_protocol_v1_StateReason_STATE_REASON_STOLEN},
        {StateReason::OtaCommand, ubisum_device_protocol_v1_StateReason_STATE_REASON_OTA_COMMAND},
        {StateReason::Unrestored, ubisum_device_protocol_v1_StateReason_STATE_REASON_UNRESTORED}
    }};
    static_assert(table.size() == kStateReasonCount, "every internal value is in the table");
    expectBothWays<StateReasonMapper>(table);
    expectUnknownReadAsNothing<StateReasonMapper, ubisum_device_protocol_v1_StateReason>();
}

// Why the chip started, on the wire.
TEST(EnumMappers, ResetReason) {
    constexpr std::array<std::pair<ResetReason, ubisum_device_protocol_v1_ResetReason>, 9> table{{
        {ResetReason::PowerOn, ubisum_device_protocol_v1_ResetReason_RESET_REASON_POWER_ON},
        {ResetReason::DeepSleepWake, ubisum_device_protocol_v1_ResetReason_RESET_REASON_DEEP_SLEEP_WAKE},
        {ResetReason::Panic, ubisum_device_protocol_v1_ResetReason_RESET_REASON_PANIC},
        {ResetReason::Watchdog, ubisum_device_protocol_v1_ResetReason_RESET_REASON_WATCHDOG},
        {ResetReason::Software, ubisum_device_protocol_v1_ResetReason_RESET_REASON_SOFTWARE},
        {ResetReason::OtaReboot, ubisum_device_protocol_v1_ResetReason_RESET_REASON_OTA_REBOOT},
        {ResetReason::ForcedSleep, ubisum_device_protocol_v1_ResetReason_RESET_REASON_FORCED_SLEEP},
        {ResetReason::Brownout, ubisum_device_protocol_v1_ResetReason_RESET_REASON_BROWNOUT},
        {ResetReason::Other, ubisum_device_protocol_v1_ResetReason_RESET_REASON_OTHER}
    }};
    expectBothWays<ResetReasonMapper>(table);
    expectUnknownReadAsNothing<ResetReasonMapper, ubisum_device_protocol_v1_ResetReason>();
}

// Why a HELLO was sent, on the wire.
TEST(EnumMappers, HelloReason) {
    constexpr std::array<std::pair<HelloReason, ubisum_device_protocol_v1_HelloReason>, 4> table{{
        {HelloReason::Binding, ubisum_device_protocol_v1_HelloReason_HELLO_REASON_BINDING},
        {HelloReason::Reset, ubisum_device_protocol_v1_HelloReason_HELLO_REASON_RESET},
        {HelloReason::Recovered, ubisum_device_protocol_v1_HelloReason_HELLO_REASON_RECOVERED},
        {HelloReason::SafeMode, ubisum_device_protocol_v1_HelloReason_HELLO_REASON_SAFE_MODE}
    }};
    expectBothWays<HelloReasonMapper>(table);
    expectUnknownReadAsNothing<HelloReasonMapper, ubisum_device_protocol_v1_HelloReason>();
}

// How a firmware update ended, on the wire.
TEST(EnumMappers, OtaOutcome) {
    constexpr std::array<std::pair<OtaOutcome, ubisum_device_protocol_v1_OtaOutcome>, 6> table{{
        {OtaOutcome::Success, ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_SUCCESS},
        {OtaOutcome::Interrupted, ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_INTERRUPTED},
        {OtaOutcome::Error, ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_ERROR},
        {OtaOutcome::ServerRefused, ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_SERVER_REFUSED},
        {OtaOutcome::NoProgress, ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_NO_PROGRESS},
        {OtaOutcome::Timeout, ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_TIMEOUT}
    }};
    expectBothWays<OtaOutcomeMapper>(table);
    expectUnknownReadAsNothing<OtaOutcomeMapper, ubisum_device_protocol_v1_OtaOutcome>();
}

// The modem's antenna on the wire.
TEST(EnumMappers, Antenna) {
    constexpr std::array<std::pair<Antenna, ubisum_device_protocol_v1_Antenna>, 2> table{{
        {Antenna::A, ubisum_device_protocol_v1_Antenna_ANTENNA_LTE_A},
        {Antenna::B, ubisum_device_protocol_v1_Antenna_ANTENNA_LTE_B}
    }};
    expectBothWays<AntennaMapper>(table);
    expectUnknownReadAsNothing<AntennaMapper, ubisum_device_protocol_v1_Antenna>();
}

// The diagnostic counters on the wire, matched by name.
TEST(EnumMappers, Counter) {
    constexpr std::array<std::pair<Counter, ubisum_device_protocol_v1_DiagnosticCounter>, 13> table{{
        {Counter::IgnoredEvents, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_IGNORED_EVENTS},
        {Counter::RepeatedTamper, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_REPEATED_TAMPER},
        {Counter::ChecksTotal, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_TOTAL},
        {Counter::ChecksByToken, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_BY_TOKEN},
        {Counter::ChecksByPhone, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_BY_PHONE},
        {Counter::ChecksNoKey, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_NO_KEY},
        {Counter::ShortIncidents, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_SHORT_INCIDENTS},
        {Counter::IncidentsClosedByKey, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_INCIDENTS_CLOSED_BY_KEY},
        {Counter::IncidentsClosedByOwner, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_INCIDENTS_CLOSED_BY_OWNER},
        {Counter::KeySearchStopped, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_KEY_SEARCH_STOPPED},
        {Counter::CommandsInDepleted, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_COMMANDS_IN_DEPLETED},
        {Counter::PersistFailed, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_PERSIST_FAILED},
        {Counter::PlanOverflow, ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_PLAN_OVERFLOW}
    }};
    static_assert(table.size() == kCounterCount, "every internal value is in the table");
    expectBothWays<CounterMapper>(table);
    expectUnknownReadAsNothing<CounterMapper, ubisum_device_protocol_v1_DiagnosticCounter>();
    EXPECT_EQ(CounterMapper::fromWire(ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_MACHINE_PROGRAM_ERROR), std::nullopt);
}

// Why a command was refused, on the wire.
TEST(EnumMappers, NackReason) {
    constexpr std::array<std::pair<NackReason, ubisum_device_protocol_v1_NackReason>, 7> table{{
        {NackReason::Busy, ubisum_device_protocol_v1_NackReason_NACK_REASON_BUSY},
        {NackReason::InvalidLimit, ubisum_device_protocol_v1_NackReason_NACK_REASON_INVALID_LIMIT},
        {NackReason::LowBattery, ubisum_device_protocol_v1_NackReason_NACK_REASON_LOW_BATTERY},
        {NackReason::InvalidConfig, ubisum_device_protocol_v1_NackReason_NACK_REASON_INVALID_CONFIG},
        {NackReason::UnknownCommand, ubisum_device_protocol_v1_NackReason_NACK_REASON_UNKNOWN_COMMAND},
        {NackReason::InvalidCommand, ubisum_device_protocol_v1_NackReason_NACK_REASON_INVALID_COMMAND},
        {NackReason::Stolen, ubisum_device_protocol_v1_NackReason_NACK_REASON_STOLEN}
    }};
    expectBothWays<NackReasonMapper>(table);
    expectUnknownReadAsNothing<NackReasonMapper, ubisum_device_protocol_v1_NackReason>();
}

// What was wrong with a command's body, on the wire.
TEST(EnumMappers, InvalidReason) {
    constexpr std::array<std::pair<InvalidReason, ubisum_device_protocol_v1_InvalidReason>, 3> table{{
        {InvalidReason::FieldMissing, ubisum_device_protocol_v1_InvalidReason_INVALID_REASON_FIELD_MISSING},
        {InvalidReason::FieldOutOfRange, ubisum_device_protocol_v1_InvalidReason_INVALID_REASON_FIELD_OUT_OF_RANGE},
        {InvalidReason::Undecodable, ubisum_device_protocol_v1_InvalidReason_INVALID_REASON_UNDECODABLE}
    }};
    expectBothWays<InvalidReasonMapper>(table);
    expectUnknownReadAsNothing<InvalidReasonMapper, ubisum_device_protocol_v1_InvalidReason>();
}

// The machine's events on the wire: the breadcrumb of a fault report.
TEST(EnumMappers, EventType) {
    constexpr std::array<std::pair<EventType, ubisum_device_protocol_v1_EventType>, 20> table{{
        {EventType::BindingComplete, ubisum_device_protocol_v1_EventType_EVENT_TYPE_BINDING_COMPLETE},
        {EventType::MotionStarted, ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOTION_STARTED},
        {EventType::MotionStopped, ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOTION_STOPPED},
        {EventType::MovementAllowed, ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOVEMENT_ALLOWED},
        {EventType::MovementUnverifiable, ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOVEMENT_UNVERIFIABLE},
        {EventType::TamperA, ubisum_device_protocol_v1_EventType_EVENT_TYPE_TAMPER_A},
        {EventType::TamperB, ubisum_device_protocol_v1_EventType_EVENT_TYPE_TAMPER_B},
        {EventType::Timer, ubisum_device_protocol_v1_EventType_EVENT_TYPE_TIMER},
        {EventType::BatteryReserve, ubisum_device_protocol_v1_EventType_EVENT_TYPE_BATTERY_RESERVE},
        {EventType::BatteryRecovered, ubisum_device_protocol_v1_EventType_EVENT_TYPE_BATTERY_RECOVERED},
        {EventType::OtaFinished, ubisum_device_protocol_v1_EventType_EVENT_TYPE_OTA_FINISHED},
        {EventType::CmdStolen, ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_STOLEN},
        {EventType::CmdCloseIncident, ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_CLOSE_INCIDENT},
        {EventType::CmdSetConfig, ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_SET_CONFIG},
        {EventType::CmdOta, ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_OTA},
        {EventType::ExternalPowerConnected, ubisum_device_protocol_v1_EventType_EVENT_TYPE_EXTERNAL_POWER_CONNECTED},
        {EventType::ExternalPowerDisconnected, ubisum_device_protocol_v1_EventType_EVENT_TYPE_EXTERNAL_POWER_DISCONNECTED},
        {EventType::FaultRecorded, ubisum_device_protocol_v1_EventType_EVENT_TYPE_FAULT_RECORDED},
        {EventType::CmdCloseStolen, ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_CLOSE_STOLEN},
        {EventType::CmdRefused, ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_REFUSED}
    }};
    static_assert(table.size() == kEventTypeCount, "every internal value is in the table");
    expectBothWays<EventTypeMapper>(table);
    expectUnknownReadAsNothing<EventTypeMapper, ubisum_device_protocol_v1_EventType>();
}

// The kinds of program faults on the wire.
TEST(EnumMappers, FaultKind) {
    constexpr std::array<std::pair<FaultKind, ubisum_device_protocol_v1_FaultKind>, 15> table{{
        {FaultKind::SourceLimit, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SOURCE_LIMIT},
        {FaultKind::OperationTimeout, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_OPERATION_TIMEOUT},
        {FaultKind::AwakeLimit, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_AWAKE_LIMIT},
        {FaultKind::WatchdogReset, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_WATCHDOG_RESET},
        {FaultKind::PanicReset, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_PANIC_RESET},
        {FaultKind::SafeMode, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SAFE_MODE},
        {FaultKind::StaleTimerEntry, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STALE_TIMER_ENTRY},
        {FaultKind::ContractViolation, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_CONTRACT_VIOLATION},
        {FaultKind::ServiceDegraded, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SERVICE_DEGRADED},
        {FaultKind::StorageReadFailed, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STORAGE_READ_FAILED},
        {FaultKind::StorageWriteFailed, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STORAGE_WRITE_FAILED},
        {FaultKind::StateMachineError, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_STATE_MACHINE_ERROR},
        {FaultKind::SnapshotLost, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SNAPSHOT_LOST},
        {FaultKind::SnapshotPartial, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SNAPSHOT_PARTIAL},
        {FaultKind::SnapshotNotWritten, ubisum_device_protocol_v1_FaultKind_FAULT_KIND_SNAPSHOT_NOT_WRITTEN}
    }};
    static_assert(table.size() == kFaultKindCount, "every internal value is in the table");
    expectBothWays<FaultKindMapper>(table);
    expectUnknownReadAsNothing<FaultKindMapper, ubisum_device_protocol_v1_FaultKind>();
}

// The guarded operations of the services on the wire.
TEST(EnumMappers, OperationKind) {
    constexpr std::array<std::pair<OperationKind, ubisum_device_protocol_v1_OperationKind>, 16> table{{
        {OperationKind::KeySearch, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_KEY_SEARCH},
        {OperationKind::Pairing, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_PAIRING},
        {OperationKind::TamperConfirm, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_TAMPER_CONFIRM},
        {OperationKind::BatteryCheck, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_BATTERY_CHECK},
        {OperationKind::GnssFix, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_GNSS_FIX},
        {OperationKind::ParkingFix, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_PARKING_FIX},
        {OperationKind::CellScan, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_CELL_SCAN},
        {OperationKind::RadioSwitch, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_RADIO_SWITCH},
        {OperationKind::ModemAttach, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MODEM_ATTACH},
        {OperationKind::ModemFirstAttach, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MODEM_FIRST_ATTACH},
        {OperationKind::Session, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_SESSION},
        {OperationKind::ModemRecovery, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MODEM_RECOVERY},
        {OperationKind::OtaDownload, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_OTA_DOWNLOAD},
        {OperationKind::OtaSelfTest, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_OTA_SELF_TEST},
        {OperationKind::MotionRead, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_MOTION_READ},
        {OperationKind::PmuRead, ubisum_device_protocol_v1_OperationKind_OPERATION_KIND_PMU_READ}
    }};
    static_assert(table.size() == kOperationKindCount, "every internal value is in the table");
    expectBothWays<OperationKindMapper>(table);
    expectUnknownReadAsNothing<OperationKindMapper, ubisum_device_protocol_v1_OperationKind>();
}

// One wake source on the wire. The start's wake mask is a set of these; the batch writer lists its bits.
TEST(EnumMappers, WakeReason) {
    constexpr std::array<std::pair<WakeReason, ubisum_device_protocol_v1_WakeReason>, 5> table{{
        {WakeReason::Timer, ubisum_device_protocol_v1_WakeReason_WAKE_REASON_TIMER},
        {WakeReason::Motion, ubisum_device_protocol_v1_WakeReason_WAKE_REASON_MOTION},
        {WakeReason::TamperA, ubisum_device_protocol_v1_WakeReason_WAKE_REASON_TAMPER_A},
        {WakeReason::TamperB, ubisum_device_protocol_v1_WakeReason_WAKE_REASON_TAMPER_B},
        {WakeReason::Pmu, ubisum_device_protocol_v1_WakeReason_WAKE_REASON_PMU}
    }};
    expectBothWays<WakeReasonMapper>(table);
    expectUnknownReadAsNothing<WakeReasonMapper, ubisum_device_protocol_v1_WakeReason>();
}

// Why the machine is depleted: None is "not set", never a wire value.
TEST(EnumMappers, DepletedCause) {
    constexpr std::array<std::pair<DepletedCause, ubisum_device_protocol_v1_DepletedCause>, 3> table{{
        {DepletedCause::Reserve, ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_RESERVE},
        {DepletedCause::Brownouts, ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_BROWNOUTS},
        {DepletedCause::Unrestored, ubisum_device_protocol_v1_DepletedCause_DEPLETED_CAUSE_UNRESTORED}
    }};
    for (const auto& [internal, onWire] : table)
    {
        EXPECT_EQ(DepletedCauseMapper::toWire(internal), onWire) << "internal " << static_cast<int>(internal);
        EXPECT_EQ(DepletedCauseMapper::fromWire(onWire), internal) << "wire " << static_cast<int>(onWire);
    }
    EXPECT_EQ(DepletedCauseMapper::toWire(DepletedCause::None), std::nullopt);
    expectUnknownReadAsNothing<DepletedCauseMapper, ubisum_device_protocol_v1_DepletedCause>();
}
