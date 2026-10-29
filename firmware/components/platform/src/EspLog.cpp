#include "platform/EspLog.h"
#include "esp_log.h"
#include <cstdio>

namespace ubisum {

void EspLog::write(LogLevel level, const char* tag, const char* fmt, va_list args)
{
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
