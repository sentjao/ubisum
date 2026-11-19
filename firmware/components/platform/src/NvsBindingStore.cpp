#include "platform/NvsBindingStore.h"
#include "NvsRecordIo.h"
#include <cstdint>

namespace ubisum {

namespace {

constexpr const char* kTag = "nvs";
constexpr const char* kBoundKey = "bound";

} // namespace

bool NvsBindingStore::isBound() const
{
    uint8_t bound = 0;
    esp_err_t code = ESP_OK;
    switch (readRecord(nvsStatus_, kBoundKey, bound, code, log_)) {
        case LoadOutcome::Found:
            return true;
        case LoadOutcome::Absent:
            return false;
        case LoadOutcome::Failed:
            log_.error(kTag, "binding: read failed: %s", esp_err_to_name(code));
            return false;
    }
    return false;
}

void NvsBindingStore::markBound()
{
    const uint8_t bound = 1;
    const esp_err_t err = writeRecord(nvsStatus_, kBoundKey, bound);
    if (err == ESP_OK)
        return;
    log_.error(kTag, "binding: write failed: %s", esp_err_to_name(err));
}

} // namespace ubisum
