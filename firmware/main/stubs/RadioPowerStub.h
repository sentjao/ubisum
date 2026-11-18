// Temporary: removed when the power service lands.
#pragma once
#include "core/loop/IRadioPower.h"
#include "core/loop/IWatchdog.h"

namespace ubisum {

// The radio ladder without a modem: nothing to switch off. It still feeds the
// watchdog, as the real ladder does between its steps.
class RadioPowerStub : public IRadioPower {
public:
    explicit RadioPowerStub(IWatchdog& watchdog) : watchdog_(watchdog) {}

    void forceOff() override { watchdog_.feed(); }

private:
    IWatchdog& watchdog_;
};

} // namespace ubisum
