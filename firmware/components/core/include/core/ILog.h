#pragma once

namespace ubisum {

// Bench log. In the field nobody reads it; diagnostics there are counters.
class ILog {
public:
    virtual ~ILog() = default;
    virtual void info(const char* msg) = 0;
};

} // namespace ubisum
