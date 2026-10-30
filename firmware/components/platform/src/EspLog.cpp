#include "platform/EspLog.h"
#include "esp_log.h"
#include <cstdio>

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
    // A line that would not be shown is not formatted either: in a release
    // build the INFO lines cost nothing.
    const esp_log_level_t espLevel = espLevelOf(level);
    if (espLevel > LOG_LOCAL_LEVEL)
        return;
    if (espLevel > esp_log_level_get(tag))
        return;

    char line[kLineLength];
    vsnprintf(line, sizeof line, fmt, args);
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
