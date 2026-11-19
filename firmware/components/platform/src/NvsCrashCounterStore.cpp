#include "platform/NvsCrashCounterStore.h"
#include "NvsRecordIo.h"

namespace ubisum {

namespace {

constexpr const char* kCrashCounterKey = "crashguard";

} // namespace

LoadResult<CrashGuardData> NvsCrashCounterStore::load()
{
    CrashGuardData d;
    esp_err_t code = ESP_OK;
    switch (readRecord(nvsStatus_, kCrashCounterKey, d, code, log_)) {
        case LoadOutcome::Found:
            return LoadResult<CrashGuardData>::found(d);
        case LoadOutcome::Absent:
            return LoadResult<CrashGuardData>::absent();
        case LoadOutcome::Failed:
            return LoadResult<CrashGuardData>::failed(code);
    }
    return LoadResult<CrashGuardData>::failed(code);
}

int32_t NvsCrashCounterStore::save(const CrashGuardData& d)
{
    return writeRecord(nvsStatus_, kCrashCounterKey, d);
}

} // namespace ubisum
