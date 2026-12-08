#pragma once
#include "esp_err.h"
#include "nvs.h"
#include "platform/NvsNamespace.h"

namespace ubisum {

// Where a record lives: a partition (nullptr: the main one, "nvs") and a
// namespace in it.
struct NvsPlace {
    const char* partition = nullptr;
    const char* space     = kNvsNamespace;
};

// One open handle for the length of a scope.
class NvsHandle {
public:
    NvsHandle(esp_err_t nvsStatus, nvs_open_mode_t mode, const NvsPlace& place = {})
    {
        status_ = nvsStatus;
        if (status_ != ESP_OK)
            return;
        if (place.partition == nullptr)
        {
            status_ = nvs_open(place.space, mode, &handle_);
        }
        else
        {
            status_ = nvs_open_from_partition(place.partition, place.space, mode, &handle_);
        }
    }
    ~NvsHandle()
    {
        if (status_ == ESP_OK)
        {
            nvs_close(handle_);
        }
    }
    NvsHandle(const NvsHandle&) = delete;
    NvsHandle& operator=(const NvsHandle&) = delete;

    esp_err_t status() const { return status_; }
    nvs_handle_t get() const { return handle_; }

private:
    esp_err_t    status_ = ESP_OK;
    nvs_handle_t handle_ = 0;
};

} // namespace ubisum
