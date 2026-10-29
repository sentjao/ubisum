#pragma once
#include "core/ILog.h"
#include "core/ISnapshotStore.h"
#include "core/loop/ICrashCounterStore.h"
#include "core/loop/IRecordLifeCounter.h"
#include "esp_err.h"

namespace ubisum {

// The records of the core in NVS, one key each, in one namespace. NVS is
// opened once by app_main and never erased; each store gets the result. When
// it was not ESP_OK the store is unavailable -- not empty: every read fails
// with that code and nothing is written.
inline constexpr const char* kNvsNamespace = "ubisum";

// The crash counter. Read and written only by the crash guard, at the start.
class NvsCrashCounterStore : public ICrashCounterStore {
public:
    explicit NvsCrashCounterStore(esp_err_t nvsStatus) : nvsStatus_(nvsStatus) {}

    CrashCounterLoad load() override;
    // 0 only after the commit.
    int32_t save(const CrashGuardData& d) override;

private:
    esp_err_t nvsStatus_;
};

// The number of the fault record's lives. The next number is stored and
// committed before it is handed out.
class NvsRecordLifeCounter : public IRecordLifeCounter {
public:
    NvsRecordLifeCounter(esp_err_t nvsStatus, ILog& log) : nvsStatus_(nvsStatus), log_(log) {}

    std::optional<uint32_t> takeNext() override;

private:
    esp_err_t nvsStatus_;
    ILog&     log_;
};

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
