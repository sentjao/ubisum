#pragma once
#include "core/Interface.h"
#include <cstdarg>

namespace ubisum {

// Lets GCC (and so the ESP-IDF build) check printf-like format strings.
// For a member function the implicit `this` is argument 1.
#if defined(__GNUC__)
#define UBISUM_PRINTF(fmt, args) [[gnu::format(printf, fmt, args)]]
#else
#define UBISUM_PRINTF(fmt, args)
#endif

enum class LogLevel { Error, Warn, Info, Debug };

// Bench log. In the field nobody reads it; diagnostics there are counters.
// One level for the whole firmware, set at compile time by the
// implementation. The tag only labels the line; it selects nothing.
class ILog : Interface {
public:
    virtual ~ILog() = default;

    // printf-like format.
    virtual void write(LogLevel level, const char* tag, const char* fmt, va_list args) = 0;

    UBISUM_PRINTF(3, 4) void error(const char* tag, const char* fmt, ...) { va_list a; va_start(a, fmt); write(LogLevel::Error, tag, fmt, a); va_end(a); }
    UBISUM_PRINTF(3, 4) void warn (const char* tag, const char* fmt, ...) { va_list a; va_start(a, fmt); write(LogLevel::Warn,  tag, fmt, a); va_end(a); }
    UBISUM_PRINTF(3, 4) void info (const char* tag, const char* fmt, ...) { va_list a; va_start(a, fmt); write(LogLevel::Info,  tag, fmt, a); va_end(a); }
    UBISUM_PRINTF(3, 4) void debug(const char* tag, const char* fmt, ...) { va_list a; va_start(a, fmt); write(LogLevel::Debug, tag, fmt, a); va_end(a); }
};

} // namespace ubisum
