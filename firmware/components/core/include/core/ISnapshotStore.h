#pragma once
#include "core/Interface.h"
#include "core/MachineSnapshot.h"
#include <optional>

namespace ubisum {

// The machine's snapshot in NVS.
class ISnapshotStore : Interface {
public:
    virtual ~ISnapshotStore() = default;

    // One atomic record, lastCmdSeq included. false: flash error.
    virtual bool persist(const MachineSnapshot& snapshot) = 0;

    // Empty if there is no record or its format is unknown. Called by
    // app_main before StateMachine::start(), not by the machine.
    virtual std::optional<MachineSnapshot> load() = 0;
};

} // namespace ubisum
