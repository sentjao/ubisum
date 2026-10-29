#pragma once
#include "core/ILog.h"
#include <cstddef>

namespace ubisum {

// The core's log on ESP-IDF's, with ESP-IDF's levels. A line longer than
// kLineLength is cut.
class EspLog : public ILog {
public:
    static constexpr size_t kLineLength = 200;

    void write(LogLevel level, const char* tag, const char* fmt, va_list args) override;
};

} // namespace ubisum
