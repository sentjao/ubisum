#pragma once
#include <cstddef>
#include <cstdint>

namespace ubisum {

// Program faults reported to support (decision Р3, F11, G7; event loop spec
// draft 6.1, section 4 and 12.6). Not shown to the owner. Each reaches the fault
// record; the 16-bit detail carries the culprit with a per-kind layout (spec
// 12.6, decision I8).
//
// Before release the list may be renumbered freely; after release new values go
// to the end only and a removed value stays reserved (decision I7). Any change
// of numbering is a format change of FaultRecordData: change its magic too.
enum class FaultKind : uint8_t {
    SourceLimit,       // A message port was replaced before the loop took it (J12).
    OperationTimeout,  // A service or driver operation overran its guard.
    AwakeLimit,        // A position's awake limit tripped (machine logic error).
    WatchdogReset,     // The task watchdog reset the device.
    PanicReset,        // A panic reset the device (a fired assert included).
    SafeMode,          // Entered safe mode (fault loop).
    StaleTimerEntry,   // An owner was told and, while free, did not take its entry (J2, J3, L1).
    ContractViolation, // A contract broken and handled explicitly, without a reboot (I9).
    ServiceDegraded,   // A hardware service gave up after its recovery ladder; detail: its OperationKind.
    StorageReadFailed, // The flash store could not be read; detail: the platform's error code.
    StorageWriteFailed,// A write to the flash store failed after three retries; detail: the error code.
    StateMachineError, // The machine broke its own invariant; detail: StateMachineErrorKind.
    SnapshotLost,      // The machine snapshot cannot be used at all; detail: the store's error code.
    SnapshotPartial,   // Snapshot fields used other than written; detail: a mask of SnapshotField bits.
    SnapshotNotWritten,// The machine snapshot was not written; detail: the store's error code.
    // New values go to the end only, and update kFaultKindCount below.
};

constexpr const char* faultName(FaultKind k) {
    switch (k) {
        case FaultKind::SourceLimit:       return "SourceLimit";
        case FaultKind::OperationTimeout:  return "OperationTimeout";
        case FaultKind::AwakeLimit:        return "AwakeLimit";
        case FaultKind::WatchdogReset:     return "WatchdogReset";
        case FaultKind::PanicReset:        return "PanicReset";
        case FaultKind::SafeMode:          return "SafeMode";
        case FaultKind::StaleTimerEntry:   return "StaleTimerEntry";
        case FaultKind::ContractViolation: return "ContractViolation";
        case FaultKind::ServiceDegraded:   return "ServiceDegraded";
        case FaultKind::StorageReadFailed: return "StorageReadFailed";
        case FaultKind::StorageWriteFailed: return "StorageWriteFailed";
        case FaultKind::StateMachineError: return "StateMachineError";
        case FaultKind::SnapshotLost:      return "SnapshotLost";
        case FaultKind::SnapshotPartial:   return "SnapshotPartial";
        case FaultKind::SnapshotNotWritten: return "SnapshotNotWritten";
    }
    return "?";
}

inline constexpr size_t kFaultKindCount = static_cast<size_t>(FaultKind::SnapshotNotWritten) + 1;

static_assert(faultName(static_cast<FaultKind>(kFaultKindCount))[0] == '?',
              "kFaultKindCount is out of date");

// "Protection is broken": a fault of these kinds makes the fault report urgent
// (spec change Ch3 10.3, kProtectionDegradingFaults). A service that gave up
// leaves the bike unguarded in that respect; safe mode means the device keeps
// failing to run at all; a store that fails cannot keep what the device must
// remember, so the device is not ready. A lost snapshot loses the position the
// device was guarding. A snapshot read only in part, or not written, keeps the
// device running: the server logs it, nothing more.
constexpr bool isProtectionDegrading(FaultKind k) {
    switch (k) {
        case FaultKind::ServiceDegraded:
        case FaultKind::SafeMode:
        case FaultKind::StorageReadFailed:
        case FaultKind::StorageWriteFailed:
        case FaultKind::SnapshotLost:
            return true;
        case FaultKind::SourceLimit:
        case FaultKind::OperationTimeout:
        case FaultKind::AwakeLimit:
        case FaultKind::WatchdogReset:
        case FaultKind::PanicReset:
        case FaultKind::StaleTimerEntry:
        case FaultKind::ContractViolation:
        case FaultKind::StateMachineError:
        case FaultKind::SnapshotPartial:
        case FaultKind::SnapshotNotWritten:
            return false;
    }
    return false;
}

// Which rule between components a ContractViolation broke: the detail of that
// fault. Only violations that are cheap to detect are listed. A late callback
// of an abandoned operation is NOT one: ending an operation with a stale token
// is a normal no-op.
enum class ContractViolationKind : uint16_t {
    DoubleRegistration,          // start() called twice on one source.
    RegistrationAfterLoopStart,  // start() after the loop began.
    ArmOutsideLoopOrBusy,        // A timer armed neither from the loop task nor by its busy owner.
    DestroyedAfterLoopStart,     // A registered source destroyed while the loop walks the list.
    CommandInDepleted,           // A command reached the machine in Depleted: the processor must not give it.
    BeginWhileBusy,              // The command processor got a new reply before it finished the last one.
    // New values go to the end only, and update kContractViolationKindCount below.
};

constexpr const char* contractViolationName(ContractViolationKind k) {
    switch (k) {
        case ContractViolationKind::DoubleRegistration:         return "DoubleRegistration";
        case ContractViolationKind::RegistrationAfterLoopStart: return "RegistrationAfterLoopStart";
        case ContractViolationKind::ArmOutsideLoopOrBusy:       return "ArmOutsideLoopOrBusy";
        case ContractViolationKind::DestroyedAfterLoopStart:    return "DestroyedAfterLoopStart";
        case ContractViolationKind::CommandInDepleted:          return "CommandInDepleted";
        case ContractViolationKind::BeginWhileBusy:             return "BeginWhileBusy";
    }
    return "?";
}

inline constexpr size_t kContractViolationKindCount =
    static_cast<size_t>(ContractViolationKind::BeginWhileBusy) + 1;

static_assert(contractViolationName(static_cast<ContractViolationKind>(kContractViolationKindCount))[0] == '?',
              "kContractViolationKindCount is out of date");

// Which invariant of its own the machine broke: the detail of a
// StateMachineError. The machine records it and goes on: one bad cell must
// not take the guard down.
enum class StateMachineErrorKind : uint16_t {
    InvalidAxisPair,        // A cell left the (state, movement) pair not allowed.
    TransitionToSameState,  // A cell asked for a transition into the state it is in.
    // New values go to the end only, and update kStateMachineErrorKindCount below.
};

constexpr const char* stateMachineErrorName(StateMachineErrorKind k) {
    switch (k) {
        case StateMachineErrorKind::InvalidAxisPair:       return "InvalidAxisPair";
        case StateMachineErrorKind::TransitionToSameState: return "TransitionToSameState";
    }
    return "?";
}

inline constexpr size_t kStateMachineErrorKindCount =
    static_cast<size_t>(StateMachineErrorKind::TransitionToSameState) + 1;

static_assert(stateMachineErrorName(static_cast<StateMachineErrorKind>(kStateMachineErrorKindCount))[0] == '?',
              "kStateMachineErrorKindCount is out of date");

// The fields of the machine snapshot, for the SnapshotPartial detail: one bit
// per value, so there may be at most 16.
enum class SnapshotField : uint8_t {
    State,
    Movement,
    PowerMode,
    Reasons,
    PrimaryReason,
    IncidentId,
    MovementConfirmed,
    IncidentTxStep,
    DepletedCause,
    LastCmdSeq,
    // New values go to the end only, and update kSnapshotFieldCount below.
};

constexpr const char* snapshotFieldName(SnapshotField f) {
    switch (f) {
        case SnapshotField::State:             return "State";
        case SnapshotField::Movement:          return "Movement";
        case SnapshotField::PowerMode:         return "PowerMode";
        case SnapshotField::Reasons:           return "Reasons";
        case SnapshotField::PrimaryReason:     return "PrimaryReason";
        case SnapshotField::IncidentId:        return "IncidentId";
        case SnapshotField::MovementConfirmed: return "MovementConfirmed";
        case SnapshotField::IncidentTxStep:    return "IncidentTxStep";
        case SnapshotField::DepletedCause:     return "DepletedCause";
        case SnapshotField::LastCmdSeq:        return "LastCmdSeq";
    }
    return "?";
}

inline constexpr size_t kSnapshotFieldCount = static_cast<size_t>(SnapshotField::LastCmdSeq) + 1;

static_assert(snapshotFieldName(static_cast<SnapshotField>(kSnapshotFieldCount))[0] == '?',
              "kSnapshotFieldCount is out of date");
static_assert(kSnapshotFieldCount <= 16, "SnapshotPartial's detail has one bit per field: 16 at most");

} // namespace ubisum
