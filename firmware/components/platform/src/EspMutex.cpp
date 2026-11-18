#include "platform/EspMutex.h"
#include "esp_log.h"
#include <cstdlib>

namespace ubisum {

namespace {
constexpr const char* kTag = "lock";
} // namespace

EspMutex::EspMutex(const char* name) : name_(name), handle_(xSemaphoreCreateMutexStatic(&storage_))
{
}

void EspMutex::lock()
{
    if (xSemaphoreTake(handle_, pdMS_TO_TICKS(kLockWaitMs)) == pdTRUE)
        return;
    ESP_LOGE(kTag, "%s not given back within %u ms: a deadlock", name_, static_cast<unsigned>(kLockWaitMs));
    abort();
}

void EspMutex::unlock()
{
    xSemaphoreGive(handle_);
}

} // namespace ubisum
