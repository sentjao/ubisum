#pragma once
#include <cstdint>

namespace ubisum {

// Where a NumberBlock stands. RTC_DATA_ATTR on the board: kept through every
// deep sleep, so a wake goes on from here; cleared by a chip reset, after
// which the block is read again from the store.
struct NumberBlockState {
    bool     started    = false;
    bool     available  = false;  // The store was readable at the start.
    uint32_t next       = 0;      // The next number to issue.
    uint32_t issuedUpTo = 0;      // The end of the reserved block, as stored.
};

} // namespace ubisum
