#pragma once
#include "NvsHandle.h"
#include "core/loop/ICrashCounterStore.h"
#include "esp_err.h"
#include "nvs.h"
#include "platform/NvsReadMapper.h"
#include <cstddef>

namespace ubisum {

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

} // namespace ubisum
