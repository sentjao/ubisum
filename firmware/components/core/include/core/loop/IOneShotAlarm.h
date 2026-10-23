#pragma once
#include "core/Interface.h"
#include <cstdint>

namespace ubisum {

// A one-shot wake-up inside a waking run (on the board esp_timer): only a hint
// "wake me about then". Expiry itself is decided by the monotonic clock, not by
// this firing (decision F8). The owner is passed once in the constructor.
class IOneShotAlarm : Interface {
public:
    virtual ~IOneShotAlarm() = default;
    virtual void setAt(uint64_t monotonicUs) = 0;
    virtual void clear() = 0;
};

} // namespace ubisum
