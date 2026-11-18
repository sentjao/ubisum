#include "core/loop/EventLoop.h"
#include "core/loop/FaultDetail.h"
#include "core/loop/FaultKind.h"
#include <algorithm>
#include <optional>

namespace ubisum {

namespace {

// The earlier of two optional moments; empty = no deadline (+inf).
std::optional<uint64_t> earliest(std::optional<uint64_t> a, std::optional<uint64_t> b) {
    if (!a) return b;
    if (!b) return a;
    return std::min(*a, *b);
}

} // namespace

SleepPlan EventLoop::runUntilSleep() {
    registry_.markLoopStarted();             // J16: a start() after this is a contract violation
    WatchdogSubscription watch(watchdog_);   // destructor: unsubscribe if subscribed (F10)
    std::optional<SleepPlan> plan;
    while (!plan) {
        watch.subscribe();                   // no-op if already subscribed
        const uint64_t now = clock_.nowMonotonicUs();
        registry_.checkGuards(now);          // G13: layer 2 acts here, visibly
        timers_.layoutExpired();             // J2, J3; reads its own clock under its mutex (P1)
        // The server's reply, when one is complete and the command processor
        // idle: before the forced plan, so an acknowledgement is applied even
        // before an emergency sleep; before the ports, so its first command can
        // go out in this same pass.
        delivery_.step(now, commands_);
        if ((plan = forced_.plan(now)))  break;                        // reads only; G1: never cancelled
        if (auto event = ports_.takeNext()) { deliver(*event); continue; }   // I1: round-robin
        if ((plan = regular_.plan(now))) break;                        // reads only; four conditions (11.3)
        watch.unsubscribe();                 // the wait is not watched
        // An absolute moment: the earliest of the planners' checks and the
        // next timer to lay out. That one may already be past -- it ripened
        // after this pass's lay-out -- and then the wait is one tick.
        const std::optional<uint64_t> checkBy =
            earliest(forced_.nextCheckTimeout(now), regular_.nextCheckTimeout(now));
        wake_.waitUntil(earliest(checkBy, timers_.nextLayoutDeadline()));
    }
    return prepareSleep(*plan);              // watched; unsubscribed on return
}

void EventLoop::deliver(const Event& event) {
    // Breadcrumb written ahead of handle(), with the position at entry (G7).
    crumb_.beginHandling(event.type(), machine_.state(), machine_.movement(), machine_.powerMode());
    machine_.handle(event);
    crumb_.endHandling();                    // breadcrumb erased (G7)
    ports_.delivered(event);                 // The step is over: the command processor moves on
    watchdog_.feed();                        // the only feeding point in a pass
}

SleepPlan EventLoop::prepareSleep(const SleepPlan& plan) {
    machine_.persistIfChanged();             // insurance snapshot, always (F4, F17)
    if (plan.reason() == SleepReason::Forced) {
        radio_.forceOff();                   // G6: ladder; feeds the watchdog between steps itself (H7)
        // OperationStuck already has OperationTimeout (with the kind) from
        // checkGuards; the forced sleep itself shows as ResetReason::ForcedSleep
        // in HELLO (J11). The other three causes are recorded here, with the
        // cause and the position (I8).
        if (plan.forcedCause() != ForcedCause::OperationStuck) {
            faults_.record(FaultKind::AwakeLimit,
                           awakeLimitDetail(plan.forcedCause(), machine_.state(),
                                            machine_.movement(), machine_.powerMode()));
        }
        forcedSleep_.markAndStepUp();         // G1: flag and pause step last, right before return
    }
    return plan;
}

} // namespace ubisum
