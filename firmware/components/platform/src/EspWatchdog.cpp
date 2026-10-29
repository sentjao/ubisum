#include "platform/EspWatchdog.h"
#include "esp_err.h"
#include "esp_task_wdt.h"

namespace ubisum {

namespace {
constexpr const char* kTag = "watchdog";
} // namespace

void EspWatchdog::subscribe()
{
    const esp_err_t err = esp_task_wdt_add(nullptr);
    if (err == ESP_OK)
        return;
    log_.error(kTag, "subscribe failed: %s", esp_err_to_name(err));
}

void EspWatchdog::unsubscribe()
{
    const esp_err_t err = esp_task_wdt_delete(nullptr);
    if (err == ESP_OK)
        return;
    log_.error(kTag, "unsubscribe failed: %s", esp_err_to_name(err));
}

void EspWatchdog::feed()
{
    // Asked first: the feed itself logs an error for a task not subscribed.
    if (esp_task_wdt_status(nullptr) != ESP_OK)
        return;
    const esp_err_t err = esp_task_wdt_reset();
    if (err == ESP_OK)
        return;
    log_.error(kTag, "feed failed: %s", esp_err_to_name(err));
}

} // namespace ubisum
