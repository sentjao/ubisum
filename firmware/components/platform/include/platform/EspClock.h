#pragma once
#include "core/IClock.h"

namespace ubisum {

// The monotonic clock: the RTC time. It runs through deep sleep and is never
// set; only a power loss starts it again.
class EspClock : public IClock {
public:
    uint64_t nowMonotonicUs() const override;
};

} // namespace ubisum
