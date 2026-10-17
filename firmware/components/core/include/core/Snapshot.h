#pragma once
#include "core/Types.h"
#include <cstdint>
#include <type_traits>

namespace ubisum {

// Version of the snapshot record format. Bump on any change of the fields or
// of the StateReason bit numbers.
inline constexpr uint16_t kSnapshotFormat = 1;

// The machine's snapshot: one NVS record, written as a whole (spec 5.2,
// sections 4.4 and 9.4). lastCmdSeq is in the same record on purpose: the
// state and the command counter are saved together or not at all.
// Default values are the position of a device with no snapshot yet.
struct MachineSnapshot {
    uint16_t      formatVersion     = kSnapshotFormat;
    State         state             = State::Setup;
    Movement      movement          = Movement::Stopped;
    PowerMode     powerMode         = PowerMode::Normal;
    StateReasons  reasons           = StateReasons::of(StateReason::Unbound);
    StateReason   primaryReason     = StateReason::Unbound;
    IncidentId    incidentId        = 0;      // Current incident; 0 - none.
    IncidentId    lastIncidentId    = 0;      // Last number handed out.
    bool          movementConfirmed = false;
    uint8_t       incidentTxStep    = 0;
    DepletedCause depletedCause     = DepletedCause::None;
    CmdSeq        lastCmdSeq        = 0;

    friend bool operator==(const MachineSnapshot&, const MachineSnapshot&) = default;
};
static_assert(std::is_trivially_copyable_v<MachineSnapshot>);

// Machine data that survives deep sleep but not a reset (IRetainedStore; on
// the board, RTC memory). Not in the NVS snapshot: it changes on every
// transition, and flash would wear out.
struct RetainedState {
    uint64_t stateEnteredUs        = 0;      // For the time-in-state counter.
    uint64_t lastKeyConfirmedUs    = 0;      // Last time a key answered.
    bool     lastKeyConfirmedValid = false;

    friend bool operator==(const RetainedState&, const RetainedState&) = default;
};
static_assert(std::is_trivially_copyable_v<RetainedState>);

// The two paths of app_main (spec 5.2, section 8).
enum class StartKind : uint8_t {
    ColdOrReset,    // Power-on or any reset: the restore table.
    DeepSleepWake,  // Wake from deep sleep: the snapshot as it is.
};

// Why the processor was reset; for HELLO and counters (HLD section 18.1).
enum class ResetReason : uint8_t {
    None,       // Not a reset: HELLO after binding.
    PowerOn,
    Brownout,
    Watchdog,
    Panic,
    Software,
    OtaReboot,
    Other,
};

struct StartInfo {
    StartKind     kind                 = StartKind::ColdOrReset;
    ResetReason   resetReason          = ResetReason::PowerOn;
    // Brownout resets in a row reached brownoutsBeforeSleep (counted by the
    // power service, HLD section 16.3).
    bool          brownoutLimitReached = false;
};

const char* resetReasonName(ResetReason r);

} // namespace ubisum
