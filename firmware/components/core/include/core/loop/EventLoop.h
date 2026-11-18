#pragma once
#include "core/Event.h"
#include "core/IClock.h"
#include "core/loop/ActivityRegistry.h"
#include "core/loop/ForcedSleepState.h"
#include "core/loop/IBreadcrumb.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IMachine.h"
#include "core/loop/IPorts.h"
#include "core/commands/ICommandIntake.h"
#include "core/loop/IRadioPower.h"
#include "core/loop/IReplyDelivery.h"
#include "core/loop/ISleepPlanner.h"
#include "core/loop/ITimerSchedule.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/IWatchdog.h"
#include "core/loop/SleepPlan.h"

namespace ubisum {

struct EventLoopDeps {
    IWakeSignal&      wake;
    IPorts&           ports;
    ITimerLayout&     timers;
    IReplyDelivery&   delivery;
    ICommandIntake&   commands;   // The command processor, handed to the delivery.
    IMachine&         machine;
    ActivityRegistry& registry;
    ISleepPlanner&    forcedPlanner;
    ISleepPlanner&    regularPlanner;
    IClock&           clock;
    IWatchdog&        watchdog;
    IBreadcrumb&      breadcrumb;
    IFaultSink&       faults;
    IRadioPower&      radio;
    ForcedSleepState& forcedSleep;
};

// The dispatcher and sleep warden around the state machine (event loop spec 7).
// The single reader of the ports: delivers events one at a time
// (run-to-completion), lays out expired timer entries, applies the server's
// reply, asks the two planners, prepares sleep. It never sleeps itself -- app_main's loop does that:
//
//     for (;;) { plan = loop.runUntilSleep(); sleep.tryDeepSleep(plan); }
//
// Every collaborator is an interface or a core value type, so the whole loop
// runs on the host with fakes.
class EventLoop {
public:
    explicit EventLoop(const EventLoopDeps& d)
        : wake_(d.wake), ports_(d.ports), timers_(d.timers), delivery_(d.delivery), commands_(d.commands),
          machine_(d.machine),
          registry_(d.registry), forced_(d.forcedPlanner), regular_(d.regularPlanner),
          clock_(d.clock), watchdog_(d.watchdog), crumb_(d.breadcrumb), faults_(d.faults),
          radio_(d.radio), forcedSleep_(d.forcedSleep) {}

    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    // Runs passes until a plan is produced, then prepares and returns it. Does
    // not sleep. Subscribed to the watchdog on every pass, unsubscribed during
    // the wait and on return (decision F10).
    SleepPlan runUntilSleep();

private:
    void      deliver(const Event& event);
    SleepPlan prepareSleep(const SleepPlan& plan);

    IWakeSignal&      wake_;
    IPorts&           ports_;
    ITimerLayout&     timers_;
    IReplyDelivery&   delivery_;
    ICommandIntake&   commands_;
    IMachine&         machine_;
    ActivityRegistry& registry_;
    ISleepPlanner&    forced_;
    ISleepPlanner&    regular_;
    IClock&           clock_;
    IWatchdog&        watchdog_;
    IBreadcrumb&      crumb_;
    IFaultSink&       faults_;
    IRadioPower&      radio_;
    ForcedSleepState& forcedSleep_;
};

} // namespace ubisum
