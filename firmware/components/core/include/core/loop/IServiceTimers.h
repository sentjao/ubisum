#pragma once
#include "core/Interface.h"
#include "core/loop/ServiceTimer.h"
#include <cstdint>

namespace ubisum {

// A service's periodic jobs (event loop spec 5.7, decision I4).
//
// The owner's order of work -- take INSIDE the operation:
//
//     runOperation(OperationKind::BatteryCheck, limit, [&](OpToken t) {
//         if (!timers.consume(ServiceTimer::BatteryCheck)) return;  // stale
//         measure(t);
//         timers.arm(ServiceTimer::BatteryCheck, kRecheckPeriod);   // still busy
//     });
//
// Period policy: re-arm at the end, now + period; missed periods are not caught
// up (I4 p.4). Arm only from the loop task or inside the owner's own operation
// (I6); arm() checks this and records ArmOutsideLoopOrBusy.
class IServiceTimers : Interface {
public:
    virtual ~IServiceTimers() = default;
    virtual void arm(ServiceTimer t, uint64_t delayUs) = 0;
    virtual void cancel(ServiceTimer t) = 0;
    virtual bool consume(ServiceTimer t) = 0;
};

// What the owner of a job receives: "the job's time has come". Called on the
// loop task -- from its lay-out or from TimerService::start() -- always OUTSIDE
// the timer service's mutex. It may come a pass later than the deadline: a job
// that needs a tighter response needs its own mechanism, not this table. Must
// not block: only set an order bit for the service's own task, which does the
// work.
class IServiceTimerSink : Interface {
public:
    virtual ~IServiceTimerSink() = default;
    virtual void onServiceTimerDue(ServiceTimer t) = 0;
};

} // namespace ubisum
