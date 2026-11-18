#include "platform/NvsRecordLifeCounter.h"
#include "NvsHandle.h"

namespace ubisum {

namespace {

constexpr const char* kTag = "nvs";
constexpr const char* kRecordLifeKey = "faultlife";

} // namespace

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

} // namespace ubisum
