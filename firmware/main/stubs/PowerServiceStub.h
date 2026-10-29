// Temporary: removed when the power service lands.
#pragma once
#include "core/IPowerStatus.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/IExternalPower.h"
#include "core/loop/IRadioPower.h"
#include "core/loop/IServiceTimers.h"
#include "core/loop/IWatchdog.h"

namespace ubisum {

// What the power service will answer, without the PMU: never on external
// power, never charge enough for an update.
class PowerStatusStub : public IPowerStatus, public IExternalPower {
public:
    bool canUpdate() const override { return false; }
    bool externalPower() const override { return false; }
};

// The owner of the power service's periodic job: the timer service wants an
// owner for every job before it starts. The job is never armed.
class BatteryJobOwnerStub : public ActivitySource, public IServiceTimerSink {
public:
    BatteryJobOwnerStub(const ActivityDeps& deps, IOpLock& lock) : ActivitySource(deps, lock) {}

    void onServiceTimerDue(ServiceTimer) override {}

protected:
    void onStart() override {}
};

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
