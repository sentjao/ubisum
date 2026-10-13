#pragma once
#include <cstdint>

namespace ubisum {

// Monotonic time (HLD section 4.1): keeps running in deep sleep, 64 bits.
// An interface, so that business logic never calls esp_timer_get_time() directly.
class IClock {
public:
    virtual ~IClock() = default;
    virtual uint64_t nowMonotonicUs() const = 0;
};

} // namespace ubisum
