#pragma once
#include <cstdint>

namespace ubisum {

// The start counter as this start counted it. RTC_DATA_ATTR on the board:
// a wake from deep sleep keeps it; a chip reset clears it and counts again.
struct BootEpochState {
    bool     known = false;
    uint32_t value = 0;
};

} // namespace ubisum
