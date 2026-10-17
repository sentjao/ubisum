#pragma once
#include "core/Interface.h"

namespace ubisum {

// Antenna loops service (HLD section 8).
class ITamperMonitor : Interface {
public:
    virtual ~ITamperMonitor() = default;

    // Takes out of service the loops that are still broken (flags
    // antennaXOutOfService). Called when an incident with TamperA / TamperB
    // is closed.
    virtual void retireBrokenLoops() = 0;
};

} // namespace ubisum
