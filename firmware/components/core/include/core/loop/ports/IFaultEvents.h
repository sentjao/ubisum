#pragma once
#include "core/Interface.h"

namespace ubisum {

// A flag, not a queue: several faults before the loop takes the flag become
// one FaultRecorded, and the machine asks the fault record what it holds.
class IFaultEvents : Interface {
public:
    virtual ~IFaultEvents() = default;
    virtual void faultRecorded() = 0;
};

} // namespace ubisum
