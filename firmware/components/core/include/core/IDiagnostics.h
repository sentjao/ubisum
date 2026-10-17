#pragma once
#include "core/Diagnostics.h"
#include "core/Interface.h"
#include "core/Types.h"
#include <cstdint>

namespace ubisum {

// Accumulating counters (HLD section 18.1).
class IDiagnostics : Interface {
public:
    virtual ~IDiagnostics() = default;
    virtual void increment(Counter c) = 0;
    virtual void addTimeInState(State s, uint64_t us) = 0;
};

} // namespace ubisum
