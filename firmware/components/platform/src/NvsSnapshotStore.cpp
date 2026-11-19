#include "platform/NvsSnapshotStore.h"
#include "NvsRecordIo.h"
#include "core/StoreErrorCodes.h"
#include "core/loop/FaultKind.h"
#include <cstdint>

namespace ubisum {

namespace {

constexpr const char* kTag = "nvs";
constexpr const char* kSnapshotKey = "snapshot";

static_assert(kStoreRecordNotFound == ESP_ERR_NVS_NOT_FOUND, "the core names the platform's own code");

} // namespace

bool NvsSnapshotStore::persist(const MachineSnapshot& snapshot)
{
    const esp_err_t err = writeRecord(nvsStatus_, kSnapshotKey, snapshot);
    if (err == ESP_OK)
        return true;
    log_.error(kTag, "snapshot: write failed: %s", esp_err_to_name(err));
    faults_.record(FaultKind::SnapshotNotWritten, static_cast<uint16_t>(err));
    return false;
}

LoadResult<MachineSnapshot> NvsSnapshotStore::load()
{
    MachineSnapshot s;
    esp_err_t code = ESP_OK;
    switch (readRecord(nvsStatus_, kSnapshotKey, s, code, log_)) {
        case LoadOutcome::Found:
            if (s.formatVersion == kSnapshotFormat)
                return LoadResult<MachineSnapshot>::found(s);
            log_.warn(kTag, "snapshot: format %u, not %u: read as none", static_cast<unsigned>(s.formatVersion),
                      static_cast<unsigned>(kSnapshotFormat));
            return LoadResult<MachineSnapshot>::absent();
        case LoadOutcome::Absent:
            return LoadResult<MachineSnapshot>::absent();
        case LoadOutcome::Failed:
            log_.error(kTag, "snapshot: read failed: %s", esp_err_to_name(code));
            faults_.record(FaultKind::SnapshotLost, static_cast<uint16_t>(code));
            return LoadResult<MachineSnapshot>::failed(code);
    }
    return LoadResult<MachineSnapshot>::failed(ESP_FAIL);
}

} // namespace ubisum
