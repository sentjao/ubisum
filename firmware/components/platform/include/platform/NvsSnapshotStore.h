#pragma once
#include "core/ILog.h"
#include "core/ISnapshotStore.h"
#include "core/MachineSnapshot.h"
#include "esp_err.h"
#include <optional>

namespace ubisum {

// The machine's snapshot: one record of a fixed layout. A record of another
// layout reads as none.
class NvsSnapshotStore : public ISnapshotStore {
public:
    NvsSnapshotStore(esp_err_t nvsStatus, ILog& log) : nvsStatus_(nvsStatus), log_(log) {}

    bool persist(const MachineSnapshot& snapshot) override;
    std::optional<MachineSnapshot> load() override;

private:
    esp_err_t nvsStatus_;
    ILog&     log_;
};

} // namespace ubisum
