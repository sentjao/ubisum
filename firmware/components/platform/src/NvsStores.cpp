#include "platform/NvsStores.h"
#include "nvs.h"
#include "platform/NvsReadMapper.h"

namespace ubisum {

namespace {

constexpr const char* kTag = "nvs";
constexpr const char* kCrashCounterKey = "crashguard";
constexpr const char* kRecordLifeKey = "faultlife";
constexpr const char* kSnapshotKey = "snapshot";

// One open handle for the length of a scope.
class NvsHandle {
public:
    NvsHandle(esp_err_t nvsStatus, nvs_open_mode_t mode)
    {
        status_ = nvsStatus;
        if (status_ != ESP_OK)
            return;
        status_ = nvs_open(kNvsNamespace, mode, &handle_);
    }
    ~NvsHandle()
    {
        if (status_ == ESP_OK)
        {
            nvs_close(handle_);
        }
    }
    NvsHandle(const NvsHandle&) = delete;
    NvsHandle& operator=(const NvsHandle&) = delete;

    esp_err_t status() const { return status_; }
    nvs_handle_t get() const { return handle_; }

private:
    esp_err_t    status_ = ESP_OK;
    nvs_handle_t handle_ = 0;
};

// Reads one record of a fixed layout.
template <typename T>
CrashCounterLoad::Outcome readRecord(esp_err_t nvsStatus, const char* key, T& out, esp_err_t& code)
{
    code = nvsStatus;
    if (code != ESP_OK)
        return CrashCounterLoad::Outcome::Failed;
    NvsHandle h(nvsStatus, NVS_READONLY);
    code = h.status();
    // The namespace is created by the first write: before it, a clean chip.
    if (code == ESP_ERR_NVS_NOT_FOUND)
        return CrashCounterLoad::Outcome::Absent;
    if (code != ESP_OK)
        return CrashCounterLoad::Outcome::Failed;
    size_t length = sizeof(T);
    code = nvs_get_blob(h.get(), key, &out, &length);
    return NvsReadMapper::fromRead(code, length, sizeof(T));
}

template <typename T>
esp_err_t writeRecord(esp_err_t nvsStatus, const char* key, const T& value)
{
    NvsHandle h(nvsStatus, NVS_READWRITE);
    if (h.status() != ESP_OK)
        return h.status();
    const esp_err_t err = nvs_set_blob(h.get(), key, &value, sizeof(T));
    if (err != ESP_OK)
        return err;
    return nvs_commit(h.get());
}

} // namespace

// --- Crash counter ----------------------------------------------------------

CrashCounterLoad NvsCrashCounterStore::load()
{
    CrashGuardData d;
    esp_err_t code = ESP_OK;
    switch (readRecord(nvsStatus_, kCrashCounterKey, d, code)) {
        case CrashCounterLoad::Outcome::Found:
            return CrashCounterLoad::found(d);
        case CrashCounterLoad::Outcome::Absent:
            return CrashCounterLoad::absent();
        case CrashCounterLoad::Outcome::Failed:
            return CrashCounterLoad::failed(code);
    }
    return CrashCounterLoad::failed(code);
}

int32_t NvsCrashCounterStore::save(const CrashGuardData& d)
{
    return writeRecord(nvsStatus_, kCrashCounterKey, d);
}

// --- Record lives -----------------------------------------------------------

std::optional<uint32_t> NvsRecordLifeCounter::takeNext()
{
    NvsHandle h(nvsStatus_, NVS_READWRITE);
    if (h.status() != ESP_OK)
    {
        log_.error(kTag, "record life: open failed: %s", esp_err_to_name(h.status()));
        return std::nullopt;
    }
    uint32_t last = 0;
    esp_err_t err = nvs_get_u32(h.get(), kRecordLifeKey, &last);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND)
    {
        log_.error(kTag, "record life: read failed: %s", esp_err_to_name(err));
        return std::nullopt;
    }
    const uint32_t next = last + 1;
    err = nvs_set_u32(h.get(), kRecordLifeKey, next);
    if (err == ESP_OK)
    {
        err = nvs_commit(h.get());
    }
    if (err != ESP_OK)
    {
        log_.error(kTag, "record life: write failed: %s", esp_err_to_name(err));
        return std::nullopt;
    }
    return next;
}

// --- Snapshot ---------------------------------------------------------------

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
