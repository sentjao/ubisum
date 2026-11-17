#pragma once
#include "core/Position.h"
#include "core/ResetReason.h"
#include "core/Types.h"
#include <cstdint>
#include <optional>
#include <type_traits>

namespace ubisum {

// Version of the snapshot record format. Bump on any change of the fields or
// of the StateReason bit numbers.
inline constexpr uint16_t kSnapshotFormat = 2;

// The position as the snapshot keeps it: the axes and the reasons, and the
// current incident, which is valid only together with them.
struct SnapshotPosition : Position {
    IncidentId incidentId = 0;   // Current incident; 0 - none.

    friend bool operator==(const SnapshotPosition&, const SnapshotPosition&) = default;
};

// The machine's snapshot: one NVS record, written as a whole. lastCmdSeq is
// in the same record on purpose: the state and the command counter are saved
// together or not at all. No position: the stored one could not be trusted,
// and the machine starts as without a snapshot; the other fields still count.
// No incident number counter: an incident's number is its INCIDENT_START's.
struct MachineSnapshot {
    uint16_t                        formatVersion     = kSnapshotFormat;
    std::optional<SnapshotPosition> position;
    bool                            movementConfirmed = false;
    uint8_t                         incidentTxStep    = 0;
    DepletedCause                   depletedCause     = DepletedCause::None;
    CmdSeq                          lastCmdSeq        = 0;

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

struct StartInfo {
    StartKind     kind                 = StartKind::ColdOrReset;
    ResetReason   resetReason          = ResetReason::PowerOn;
    // Brownout resets in a row reached brownoutsBeforeSleep (counted by the
    // power service, HLD section 16.3).
    bool          brownoutLimitReached = false;
};

} // namespace ubisum
