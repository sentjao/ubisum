#pragma once
#include "core/ILog.h"
#include <cstddef>

namespace ubisum {

// The core's log on ESP-IDF's. One level for the whole firmware, set in the
// build configuration; every line starts with the name of the task that wrote
// it. A line longer than kLineLength, the task name included, is cut.
class EspLog : public ILog {
public:
    static constexpr size_t kLineLength = 200;

    void write(LogLevel level, const char* tag, const char* fmt, va_list args) override;
};

} // namespace ubisum
