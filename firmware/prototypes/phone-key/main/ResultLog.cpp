#include "ResultLog.h"

#include <cstring>

#include "esp_partition.h"
#include "nvs.h"

namespace phonekey::ResultLog {

namespace {

constexpr const char* kPartitionLabel = "results";
constexpr auto        kPartitionSubtype = static_cast<esp_partition_subtype_t>(0x40);

constexpr const char* kNamespace = "autoloop";
constexpr const char* kKeyBoot   = "boot";
constexpr const char* kKeyRun    = "run";

const esp_partition_t* s_part = nullptr;
size_t s_size = 0;

bool isErased(const LogRecord& r) {
    const auto* p = reinterpret_cast<const uint8_t*>(&r);
    for (size_t i = 0; i < sizeof(r); ++i) {
        if (p[i] != 0xFF) return false;
    }
    return true;
}

uint16_t toMs(int32_t ms) {
    if (ms < 0) return LogRecord::kNoTime;
    return ms >= LogRecord::kNoTime ? LogRecord::kNoTime - 1 : static_cast<uint16_t>(ms);
}

} // namespace

bool init() {
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, kPartitionSubtype, kPartitionLabel);
    if (s_part == nullptr) return false;
    // Records are written in order, so the first erased slot ends the log.
    s_size = 0;
    const size_t cap = capacity();
    LogRecord r;
    while (s_size < cap && read(s_size, r) && !isErased(r)) ++s_size;
    return true;
}

size_t capacity() {
    return s_part == nullptr ? 0 : s_part->size / sizeof(LogRecord);
}

size_t size() { return s_size; }

bool append(const LogRecord& r) {
    if (s_part == nullptr || s_size >= capacity()) return false;
    if (esp_partition_write(s_part, s_size * sizeof(LogRecord), &r, sizeof(r)) != ESP_OK) return false;
    ++s_size;
    return true;
}

bool read(size_t i, LogRecord& out) {
    if (s_part == nullptr || i >= capacity()) return false;
    return esp_partition_read(s_part, i * sizeof(LogRecord), &out, sizeof(out)) == ESP_OK;
}

bool clear() {
    if (s_part == nullptr) return false;
    if (esp_partition_erase_range(s_part, 0, s_part->size) != ESP_OK) return false;
    s_size = 0;
    return true;
}

LogRecord fromResult(const CheckResult& r, uint16_t index, uint8_t boot, uint32_t uptimeS) {
    LogRecord rec{};
    rec.index = index;
    rec.boot = boot;
    rec.flags = r.keyOk ? LogRecord::kKeyOk : 0;
    rec.uptimeS = uptimeS;
    rec.connectMs = toMs(r.connectMs);
    rec.encryptMs = toMs(r.encryptMs);
    rec.nonceMs = toMs(r.nonceMs);
    rec.keyOkMs = toMs(r.keyOkMs);
    return rec;
}

uint32_t nextBoot() {
    nvs_handle_t h;
    if (nvs_open(kNamespace, NVS_READWRITE, &h) != ESP_OK) return 0;
    uint32_t boot = 0;
    nvs_get_u32(h, kKeyBoot, &boot);  // stays 0 if not found
    ++boot;
    nvs_set_u32(h, kKeyBoot, boot);
    nvs_commit(h);
    nvs_close(h);
    return boot;
}

bool loadRun(RunState& out) {
    nvs_handle_t h;
    if (nvs_open(kNamespace, NVS_READONLY, &h) != ESP_OK) return false;
    size_t size = sizeof(out);
    esp_err_t err = nvs_get_blob(h, kKeyRun, &out, &size);
    nvs_close(h);
    return err == ESP_OK && size == sizeof(out);
}

bool saveRun(const RunState& s) {
    nvs_handle_t h;
    if (nvs_open(kNamespace, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, kKeyRun, &s, sizeof(s));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

} // namespace phonekey::ResultLog
