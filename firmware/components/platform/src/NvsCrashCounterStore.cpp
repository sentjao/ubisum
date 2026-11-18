#include "platform/NvsCrashCounterStore.h"
#include "NvsRecordIo.h"

namespace ubisum {

namespace {

constexpr const char* kCrashCounterKey = "crashguard";

} // namespace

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

} // namespace ubisum
