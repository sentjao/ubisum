#include "platform/EspLog.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include <cstdio>

// One log level for the whole firmware, set in the build configuration: no
// per-tag levels and no level changes at run time. The tag only labels the
// line. The SDK then checks no tag and takes no lock to decide on a line.
// To allow a run-time level, change this decision here first.
#if !CONFIG_LOG_TAG_LEVEL_IMPL_NONE || CONFIG_LOG_DYNAMIC_LEVEL_CONTROL || CONFIG_LOG_MASTER_LEVEL
#error "One log level for the firmware: set LOG_TAG_LEVEL_IMPL_NONE, turn LOG_DYNAMIC_LEVEL_CONTROL and LOG_MASTER_LEVEL off (see EspLog.cpp)"
#endif

namespace ubisum {

namespace {

esp_log_level_t espLevelOf(LogLevel level)
{
    switch (level) {
        case LogLevel::Error:
            return ESP_LOG_ERROR;
        case LogLevel::Warn:
            return ESP_LOG_WARN;
        case LogLevel::Info:
            return ESP_LOG_INFO;
        case LogLevel::Debug:
            return ESP_LOG_DEBUG;
    }
    return ESP_LOG_ERROR;
}

} // namespace

void EspLog::write(LogLevel level, const char* tag, const char* fmt, va_list args)
{
    // A level above the build's maximum is rejected before this adapter
    // formats anything; what the caller did to prepare the arguments is
    // already spent.
    const esp_log_level_t espLevel = espLevelOf(level);
    if (espLevel > LOG_LOCAL_LEVEL)
        return;

    // Every line names the task that wrote it.
    char line[kLineLength];
    const int prefix = snprintf(line, sizeof line, "[%s] ", pcTaskGetName(nullptr));
    if (prefix < 0 || prefix >= static_cast<int>(sizeof line))
        return;
    vsnprintf(line + prefix, sizeof line - prefix, fmt, args);
    switch (level) {
        case LogLevel::Error:
            ESP_LOGE(tag, "%s", line);
            return;
        case LogLevel::Warn:
            ESP_LOGW(tag, "%s", line);
            return;
        case LogLevel::Info:
            ESP_LOGI(tag, "%s", line);
            return;
        case LogLevel::Debug:
            ESP_LOGD(tag, "%s", line);
            return;
    }
}

} // namespace ubisum
