#include "platform/EspClock.h"
#include "esp_rtc_time.h"

namespace ubisum {

uint64_t EspClock::nowMonotonicUs() const
{
    return esp_rtc_get_time_us();
}

} // namespace ubisum
