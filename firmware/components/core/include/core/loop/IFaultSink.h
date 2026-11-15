#pragma once
#include "core/Interface.h"
#include "core/loop/FaultKind.h"
#include <cstdint>

namespace ubisum {

// Where program faults are reported. FaultRecorder implements it; ports, the
// activity registry, the timer service and the loop depend on it, and tests
// inject a fake. The detail is 16 bits, laid out per kind (spec 12.6, I8).
class IFaultSink : Interface {
public:
    virtual ~IFaultSink() = default;
    virtual void record(FaultKind kind, uint16_t detail) = 0;

    // Convenience for a ContractViolation.
    void recordContract(ContractViolationKind kind)
    {
        record(FaultKind::ContractViolation, static_cast<uint16_t>(kind));
    }
};

} // namespace ubisum
