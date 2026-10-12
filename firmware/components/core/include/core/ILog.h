#pragma once

namespace ubisum {

class ILog {
public:
    virtual ~ILog() = default;
    virtual void info(const char* msg) = 0;
};

} // namespace ubisum
