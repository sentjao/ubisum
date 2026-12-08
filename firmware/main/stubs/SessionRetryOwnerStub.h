// Temporary: removed when the session lands.
#pragma once
#include "core/loop/ActivitySource.h"
#include "core/loop/ILock.h"
#include "core/loop/IServiceTimers.h"
#include "core/loop/ServiceTimer.h"

namespace ubisum {

// The owner of the session's retry: the timer service wants an owner for
// every job before it starts. The retry is never armed.
class SessionRetryOwnerStub : public ActivitySource, public IServiceTimerSink {
public:
    SessionRetryOwnerStub(const ActivityDeps& deps, IOpLock& lock) : ActivitySource(deps, lock) {}

    void onServiceTimerDue(ServiceTimer) override {}

protected:
    void onStart(const ServiceStart&) override {}
};

} // namespace ubisum
