#pragma once
#include "core/SnapshotPosition.h"
#include "core/Types.h"
#include <cstdint>
#include <optional>
#include <type_traits>

namespace ubisum {

// Version of the snapshot record format. Bump on any change of the fields or
// of the StateReason bit numbers.
inline constexpr uint16_t kSnapshotFormat = 2;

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

} // namespace ubisum
