#pragma once
#include "core/Interface.h"

namespace ubisum {

// What the machine needs from the power service (HLD section 16).
class IPowerStatus : Interface {
public:
    virtual ~IPowerStatus() = default;

    // Charge at least otaMinBattery, or charging.
    virtual bool canUpdate() const = 0;
};

} // namespace ubisum
