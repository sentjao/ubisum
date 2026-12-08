#pragma once
#include <cstdint>

namespace ubisum {

// What UtcClock keeps: the server's time and the monotonic moment it was set.
// RTC_DATA_ATTR on the board: kept through deep sleep, cleared by any other
// start -- after a reset the time of day is unknown until the next reply.
struct UtcClockState {
    bool     isSet       = false;
    int64_t  unixS       = 0;
    uint64_t monotonicUs = 0;
};

} // namespace ubisum
