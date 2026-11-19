// Temporary: removed when the power service lands.
#pragma once
#include "core/loop/ActivitySource.h"
#include "core/loop/ILock.h"
#include "core/loop/IServiceTimers.h"
#include "core/loop/ServiceTimer.h"

namespace ubisum {

// The owner of the power service's periodic job: the timer service wants an
// owner for every job before it starts. The job is never armed.
class BatteryJobOwnerStub : public ActivitySource, public IServiceTimerSink {
public:
    BatteryJobOwnerStub(const ActivityDeps& deps, IOpLock& lock) : ActivitySource(deps, lock) {}

    void onServiceTimerDue(ServiceTimer) override {}

protected:
    void onStart(const ServiceStart&) override {}
};

} // namespace ubisum
