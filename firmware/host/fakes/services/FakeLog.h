#pragma once
#include "core/ILog.h"
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

namespace ubisum::fakes {

class FakeLog : public ILog {
public:
    void write(LogLevel level, const char* tag, const char* fmt, va_list args) override {
        char buf[256];
        std::vsnprintf(buf, sizeof buf, fmt, args);
        lines.push_back(std::string(level == LogLevel::Error ? "E " : "  ") + tag + ": " + buf);
    }
    std::vector<std::string> lines;
};

} // namespace ubisum::fakes
