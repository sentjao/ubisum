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
    }
    return "?";
}

inline constexpr size_t kFaultKindCount = static_cast<size_t>(FaultKind::StorageWriteFailed) + 1;

static_assert(faultName(static_cast<FaultKind>(kFaultKindCount))[0] == '?',
              "kFaultKindCount is out of date");

// "Protection is broken": a fault of these kinds makes the fault report urgent
// (spec change Ch3 10.3, kProtectionDegradingFaults). A service that gave up
// leaves the bike unguarded in that respect; safe mode means the device keeps
// failing to run at all; a store that fails cannot keep what the device must
// remember, so the device is not ready.
constexpr bool isProtectionDegrading(FaultKind k) {
    switch (k) {
        case FaultKind::ServiceDegraded:
        case FaultKind::SafeMode:
        case FaultKind::StorageReadFailed:
        case FaultKind::StorageWriteFailed:
            return true;
        case FaultKind::SourceLimit:
        case FaultKind::OperationTimeout:
        case FaultKind::AwakeLimit:
        case FaultKind::WatchdogReset:
        case FaultKind::PanicReset:
        case FaultKind::StaleTimerEntry:
        case FaultKind::ContractViolation:
            return false;
    }
    return false;
}

// Which contract a ContractViolation broke: the detail of that fault (spec 4,
// verdicts on ОТКР-19). Only violations that are cheap to detect are listed.
// A late callback of an abandoned operation is NOT one: ending an operation with
// a stale token is a normal no-op.
enum class ContractId : uint16_t {
    DoubleRegistration,          // start() called twice on one source (I3, K11).
    RegistrationAfterLoopStart,  // start() after the loop began (J16).
    ArmOutsideLoopOrBusy,        // A timer armed neither from the loop task nor by its busy owner (I6).
    DestroyedAfterLoopStart,     // A registered source destroyed while the loop walks the list (P7).
    // New values go to the end only.
};

} // namespace ubisum
