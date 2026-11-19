#pragma once
#include "core/ILog.h"
#include "core/ISnapshotStore.h"
#include "core/LoadResult.h"
#include "core/MachineSnapshot.h"
#include "core/loop/IFaultSink.h"
#include "esp_err.h"

namespace ubisum {

// The machine's snapshot: one record of a fixed layout. A record of another
// layout reads as none. A record that cannot be read is recorded here as a
// lost snapshot, a write that fails as a snapshot not written: only the store
// knows the error code.
class NvsSnapshotStore : public ISnapshotStore {
public:
    NvsSnapshotStore(esp_err_t nvsStatus, ILog& log, IFaultSink& faults)
        : nvsStatus_(nvsStatus), log_(log), faults_(faults)
    {
    }

    bool persist(const MachineSnapshot& snapshot) override;
    LoadResult<MachineSnapshot> load() override;

private:
    esp_err_t   nvsStatus_;
    ILog&       log_;
    IFaultSink& faults_;
};

} // namespace ubisum
