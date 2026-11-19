#pragma once
#include "core/Interface.h"
#include "core/LoadResult.h"
#include "core/MachineSnapshot.h"

namespace ubisum {

// The machine's snapshot in NVS.
class ISnapshotStore : Interface {
public:
    virtual ~ISnapshotStore() = default;

    // One atomic record, lastCmdSeq included. false: flash error.
    virtual bool persist(const MachineSnapshot& snapshot) = 0;

    // Absent: no record, or a record of another format. Failed: the record
    // cannot be read; the store has already recorded SnapshotLost with its
    // own error code. Found: the snapshot. Called by the core's start before
    // the services start, not by the machine.
    virtual LoadResult<MachineSnapshot> load() = 0;
};

} // namespace ubisum
