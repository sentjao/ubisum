#pragma once
#include "core/Interface.h"
#include <cstdint>

namespace ubisum {

// Monotonic time (HLD section 4.1): keeps running through deep sleep, reset
// only when power is removed. The machine never calls esp_timer directly.
class IClock : Interface {
public:
    virtual ~IClock() = default;
    virtual uint64_t nowMonotonicUs() const = 0;
};

} // namespace ubisum
