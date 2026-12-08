#pragma once
#include "NvsHandle.h"
#include "core/ILog.h"
#include "core/LoadOutcome.h"
#include "esp_err.h"
#include "nvs.h"
#include "platform/NvsReadMapper.h"
#include <cstddef>

namespace ubisum {

// A record that cannot be read is read again at once: a flash read can fail
// once and succeed the next time. The first success ends the attempts.
inline constexpr int kReadAttempts = 3;

// One attempt to read one record of a fixed layout.
template <typename T>
LoadOutcome readRecordOnce(esp_err_t nvsStatus, const char* key, T& out, esp_err_t& code, const NvsPlace& place)
{
    NvsHandle h(nvsStatus, NVS_READONLY, place);
    code = h.status();
    // The namespace is created by the first write: before it, a clean chip.
    if (code == ESP_ERR_NVS_NOT_FOUND)
        return LoadOutcome::Absent;
    if (code != ESP_OK)
        return LoadOutcome::Failed;
    size_t length = sizeof(T);
    code = nvs_get_blob(h.get(), key, &out, &length);
    return NvsReadMapper::fromRead(code, length, sizeof(T));
}

// Reads one record of a fixed layout, up to kReadAttempts times while it
// cannot be read; every failed attempt is logged.
template <typename T>
LoadOutcome readRecord(esp_err_t nvsStatus, const char* key, T& out, esp_err_t& code, ILog& log,
                       const NvsPlace& place = {})
{
    code = nvsStatus;
    // NVS did not open at boot: every attempt would fail with the same code.
    if (code != ESP_OK)
        return LoadOutcome::Failed;
    LoadOutcome outcome = LoadOutcome::Failed;
    for (int attempt = 1; attempt <= kReadAttempts; ++attempt)
    {
        outcome = readRecordOnce(nvsStatus, key, out, code, place);
        if (outcome != LoadOutcome::Failed)
            return outcome;
        log.warn("nvs", "%s: read failed (attempt %d of %d): %s", key, attempt, kReadAttempts, esp_err_to_name(code));
    }
    return outcome;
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
