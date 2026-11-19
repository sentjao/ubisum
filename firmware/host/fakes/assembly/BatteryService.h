#pragma once
#include "assembly/RigTime.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/ILock.h"
#include "core/loop/IServiceTimers.h"
#include "core/loop/OpToken.h"
#include "core/loop/OperationKind.h"
#include "core/loop/ServiceStart.h"
#include "core/loop/ServiceTimer.h"
#include <cstdint>
#include <functional>
#include <optional>

namespace ubisum::fakes {

// The power service's periodic job (BatteryCheck): the timer service needs an
// owner for every service job before start(). With a period it measures and
// re-arms; without one it never runs.
class BatteryService : public ActivitySource, public IServiceTimerSink {
public:
    BatteryService(const ActivityDeps& deps, IOpLock& lock, IServiceTimers& timers)
        : ActivitySource(deps, lock), timers_(timers)
    {
    }
    std::optional<uint64_t> periodUs;
    bool armOnRecovery = false;  // On the recovery path the service arms its job when it starts.
    bool order = false;  // The order bit (spec 5.8 p. 8).
    int  measurements = 0;
    std::function<void()> onStarted;   // Optional: told when the service starts.
    std::optional<ServiceStart> started;   // What its start told it.
    std::function<void()> onDue;       // Optional: told when its job comes due.

    void onServiceTimerDue(ServiceTimer) override {
        order = true;
        if (onDue)
        {
            onDue();
        }
    }
    // The service's own task: runs the job, if ordered.
    void serviceTask() {
        if (!order)
            return;
        order = false;
        runOperation(OperationKind::BatteryCheck, 10 * kAsmSec, [&](OpToken) {
            if (!timers_.consume(ServiceTimer::BatteryCheck))
                return;
            ++measurements;
            if (periodUs)
            {
                timers_.arm(ServiceTimer::BatteryCheck, *periodUs);
            }
        });
    }

protected:
    void onStart(const ServiceStart& s) override {
        started = s;
        if (onStarted)
        {
            onStarted();
        }
        if (s.recover && armOnRecovery && periodUs)
        {
            timers_.arm(ServiceTimer::BatteryCheck, *periodUs);
        }
    }

private:
    IServiceTimers& timers_;
};

} // namespace ubisum::fakes
