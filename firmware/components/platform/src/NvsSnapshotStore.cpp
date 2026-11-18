#include "platform/NvsSnapshotStore.h"
#include "NvsRecordIo.h"

namespace ubisum {

namespace {

constexpr const char* kTag = "nvs";
constexpr const char* kSnapshotKey = "snapshot";

} // namespace

bool NvsSnapshotStore::persist(const MachineSnapshot& snapshot)
{
    const esp_err_t err = writeRecord(nvsStatus_, kSnapshotKey, snapshot);
    if (err == ESP_OK)
        return true;
    log_.error(kTag, "snapshot: write failed: %s", esp_err_to_name(err));
    return false;
}

std::optional<MachineSnapshot> NvsSnapshotStore::load()
{
    MachineSnapshot s;
    esp_err_t code = ESP_OK;
    switch (readRecord(nvsStatus_, kSnapshotKey, s, code)) {
        case CrashCounterLoad::Outcome::Found:
            if (s.formatVersion == kSnapshotFormat)
                return s;
            log_.warn(kTag, "snapshot: format %u, not %u: read as none", static_cast<unsigned>(s.formatVersion),
                      static_cast<unsigned>(kSnapshotFormat));
            return std::nullopt;
        case CrashCounterLoad::Outcome::Absent:
            return std::nullopt;
        case CrashCounterLoad::Outcome::Failed:
            log_.error(kTag, "snapshot: read failed: %s", esp_err_to_name(code));
            return std::nullopt;
    }
    return std::nullopt;
}

} // namespace ubisum
