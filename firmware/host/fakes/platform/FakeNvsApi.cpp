// The NVS functions the stores call, and esp_err_to_name, defined over the
// fake NVS for the host tests.
#include "platform/FakeNvs.h"
#include <cstring>

using ubisum::fakes::FakeNvs;

namespace {

constexpr nvs_handle_t kHandle = 1;

bool takeError(std::deque<esp_err_t>& errors, esp_err_t& code)
{
    if (errors.empty())
        return false;
    code = errors.front();
    errors.pop_front();
    return true;
}

} // namespace

esp_err_t nvs_open(const char* namespace_name, nvs_open_mode_t open_mode, nvs_handle_t* out_handle)
{
    return nvs_open_from_partition("", namespace_name, open_mode, out_handle);
}

// One store for every partition and namespace: a test reads the place of the
// last open.
esp_err_t nvs_open_from_partition(const char* part_name, const char* namespace_name, nvs_open_mode_t open_mode,
                                  nvs_handle_t* out_handle)
{
    FakeNvs& nvs = FakeNvs::instance();
    nvs.openedPartition = part_name;
    nvs.openedNamespace = namespace_name;
    esp_err_t code = ESP_OK;
    if (takeError(nvs.openErrors, code))
        return code;
    if (open_mode == NVS_READONLY && !nvs.namespaceCreated)
        return ESP_ERR_NVS_NOT_FOUND;
    if (open_mode == NVS_READWRITE)
    {
        nvs.namespaceCreated = true;
    }
    ++nvs.opens;
    *out_handle = kHandle;
    return ESP_OK;
}

esp_err_t nvs_get_blob(nvs_handle_t /*handle*/, const char* key, void* out_value, size_t* length)
{
    FakeNvs& nvs = FakeNvs::instance();
    ++nvs.reads;
    esp_err_t code = ESP_OK;
    if (takeError(nvs.readErrors, code))
        return code;
    const auto it = nvs.records.find(key);
    if (it == nvs.records.end())
        return ESP_ERR_NVS_NOT_FOUND;
    // As NVS: a buffer too small for the record is refused, a larger one
    // takes the record and its length.
    if (*length < it->second.size())
        return ESP_ERR_NVS_INVALID_LENGTH;
    std::memcpy(out_value, it->second.data(), it->second.size());
    *length = it->second.size();
    return ESP_OK;
}

esp_err_t nvs_set_blob(nvs_handle_t /*handle*/, const char* key, const void* value, size_t length)
{
    FakeNvs& nvs = FakeNvs::instance();
    if (nvs.writeError != ESP_OK)
        return nvs.writeError;
    const auto* bytes = static_cast<const uint8_t*>(value);
    nvs.records[key] = std::vector<uint8_t>(bytes, bytes + length);
    return ESP_OK;
}

esp_err_t nvs_commit(nvs_handle_t /*handle*/)
{
    return ESP_OK;
}

void nvs_close(nvs_handle_t /*handle*/)
{
    ++FakeNvs::instance().closes;
}

const char* esp_err_to_name(esp_err_t code)
{
    switch (code)
    {
        case ESP_OK:                       return "ESP_OK";
        case ESP_FAIL:                     return "ESP_FAIL";
        case ESP_ERR_NVS_NOT_INITIALIZED:  return "ESP_ERR_NVS_NOT_INITIALIZED";
        case ESP_ERR_NVS_NOT_FOUND:        return "ESP_ERR_NVS_NOT_FOUND";
        case ESP_ERR_NVS_TYPE_MISMATCH:    return "ESP_ERR_NVS_TYPE_MISMATCH";
        case ESP_ERR_NVS_NOT_ENOUGH_SPACE: return "ESP_ERR_NVS_NOT_ENOUGH_SPACE";
        case ESP_ERR_NVS_INVALID_HANDLE:   return "ESP_ERR_NVS_INVALID_HANDLE";
        case ESP_ERR_NVS_INVALID_LENGTH:   return "ESP_ERR_NVS_INVALID_LENGTH";
        default:                           return "UNKNOWN ERROR";
    }
}
