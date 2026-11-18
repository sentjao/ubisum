#pragma once
#include "esp_err.h"
#include "nvs.h"
#include "platform/NvsNamespace.h"

namespace ubisum {

// One open handle for the length of a scope.
class NvsHandle {
public:
    NvsHandle(esp_err_t nvsStatus, nvs_open_mode_t mode)
    {
        status_ = nvsStatus;
        if (status_ != ESP_OK)
            return;
        status_ = nvs_open(kNvsNamespace, mode, &handle_);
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
