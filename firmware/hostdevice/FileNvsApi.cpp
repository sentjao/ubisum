// NVS's functions, as the board's NVS stores call them (espshim/nvs.h), over
// files: the stores themselves (NvsNumberStore, NvsSnapshotStore,
// NvsBindingStore, NvsCrashCounterStore, NvsRecordLifeCounter) are the
// board's code. A record is written to a new file and renamed over the old
// one, so a killed process leaves the old record or the new one. A namespace
// exists once it was opened for writing, as on a clean chip.
#include "FileNvsApi.h"
#include "esp_err.h"
#include "nvs.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::mutex                    lock;
fs::path                      root = "hostdevice-data/nvs";
std::map<nvs_handle_t, fs::path> opened;
nvs_handle_t                  nextHandle = 1;

fs::path keyPath(nvs_handle_t handle, const char* key)
{
    const auto it = opened.find(handle);
    return it == opened.end() ? fs::path() : it->second / key;
}

} // namespace

namespace ubisum::hostdevice {

void setNvsFolder(const std::string& folder)
{
    std::lock_guard<std::mutex> g(lock);
    root = folder;
}

} // namespace ubisum::hostdevice

esp_err_t nvs_open(const char* namespace_name, nvs_open_mode_t open_mode, nvs_handle_t* out_handle)
{
    return nvs_open_from_partition("nvs", namespace_name, open_mode, out_handle);
}

esp_err_t nvs_open_from_partition(const char* part_name, const char* namespace_name, nvs_open_mode_t open_mode,
                                  nvs_handle_t* out_handle)
{
    std::lock_guard<std::mutex> g(lock);
    const fs::path  folder = root / part_name / namespace_name;
    std::error_code       error;
    const fs::file_status status = fs::status(folder, error);
    if (status.type() != fs::file_type::directory)
    {
        // Not there only when the file system says so; any other error, or
        // something else in the namespace's place, is a failed read, as the
        // board's NVS reports it.
        if (status.type() != fs::file_type::not_found)
            return ESP_FAIL;
        if (open_mode == NVS_READONLY)
            return ESP_ERR_NVS_NOT_FOUND;
        fs::create_directories(folder, error);
        if (error)
            return ESP_FAIL;
    }
    *out_handle = nextHandle++;
    opened[*out_handle] = folder;
    return ESP_OK;
}

esp_err_t nvs_get_blob(nvs_handle_t handle, const char* key, void* out_value, size_t* length)
{
    std::lock_guard<std::mutex> g(lock);
    const fs::path path = keyPath(handle, key);
    if (path.empty())
        return ESP_ERR_NVS_INVALID_HANDLE;
    // A key that is not there is NOT_FOUND; one that is there and cannot be
    // read is a failure, never "not there".
    std::error_code error;
    const bool      exists = fs::exists(path, error);
    if (error && error != std::errc::no_such_file_or_directory)
        return ESP_FAIL;
    if (!exists)
        return ESP_ERR_NVS_NOT_FOUND;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return ESP_FAIL;
    const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad())
        return ESP_FAIL;
    // As NVS: a buffer too small for the record is refused, a larger one
    // takes the record and its length; no buffer asks for the length.
    if (out_value != nullptr)
    {
        if (*length < bytes.size())
            return ESP_ERR_NVS_INVALID_LENGTH;
        std::copy(bytes.begin(), bytes.end(), static_cast<char*>(out_value));
    }
    *length = bytes.size();
    return ESP_OK;
}

esp_err_t nvs_set_blob(nvs_handle_t handle, const char* key, const void* value, size_t length)
{
    std::lock_guard<std::mutex> g(lock);
    const fs::path path = keyPath(handle, key);
    if (path.empty())
        return ESP_ERR_NVS_INVALID_HANDLE;
    fs::path temp = path;
    temp += ".new";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(static_cast<const char*>(value), static_cast<std::streamsize>(length));
        if (!out.flush())
            return ESP_FAIL;
    }
    std::error_code error;
    fs::rename(temp, path, error);
    return error ? ESP_FAIL : ESP_OK;
}

// A number as its four bytes, little-endian, a record of its own; NVS keeps
// numbers apart from blobs, which no store here mixes under one key.
esp_err_t nvs_get_u32(nvs_handle_t handle, const char* key, uint32_t* out_value)
{
    uint8_t      bytes[4] = {};
    size_t       length = sizeof bytes;
    const esp_err_t err = nvs_get_blob(handle, key, bytes, &length);
    if (err != ESP_OK)
        return err;
    if (length != sizeof bytes)
        return ESP_ERR_NVS_TYPE_MISMATCH;
    *out_value = static_cast<uint32_t>(bytes[0]) | static_cast<uint32_t>(bytes[1]) << 8 |
                 static_cast<uint32_t>(bytes[2]) << 16 | static_cast<uint32_t>(bytes[3]) << 24;
    return ESP_OK;
}

esp_err_t nvs_set_u32(nvs_handle_t handle, const char* key, uint32_t value)
{
    const uint8_t bytes[4] = {static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8),
                              static_cast<uint8_t>(value >> 16), static_cast<uint8_t>(value >> 24)};
    return nvs_set_blob(handle, key, bytes, sizeof bytes);
}

esp_err_t nvs_commit(nvs_handle_t)
{
    return ESP_OK;   // Every write is already in its file.
}

void nvs_close(nvs_handle_t handle)
{
    std::lock_guard<std::mutex> g(lock);
    opened.erase(handle);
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
