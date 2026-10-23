#pragma once
#include "core/Interface.h"

namespace ubisum {

// Whether external (USB) power is present right now (decision H1, G5). An
// atomic bool written by the power task on a PMU VBUS IRQ and read by the loop
// and the planners; the connect/disconnect events only wake the loop, the
// sleep decision reads this.
//
// Kept distinct from the state machine's IPowerStatus (which answers
// canUpdate()): part II of the state-machine spec adds externalPower() to the
// power service's contract, and the one power service implements both. Tests
// inject a settable fake.
class IExternalPower : Interface {
public:
    virtual ~IExternalPower() = default;
    virtual bool externalPower() const = 0;
};

} // namespace ubisum
