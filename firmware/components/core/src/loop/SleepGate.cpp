#include "core/loop/SleepGate.h"
#include "core/loop/LoopConfig.h"
#include <cassert>

namespace ubisum {

SleepGate::SleepGate(IGateSync& sync, const ITaskIdentity& tasks)
    : sync_(sync), tasks_(tasks), loopTask_(tasks.current()) {}

void SleepGate::close() {
    sync_.lock();
    closed_ = true;
    sync_.clearOpenSignal();
    sync_.unlock();
}

void SleepGate::open() {
    sync_.lock();
    closed_ = false;
    sync_.unlock();
    sync_.signalOpen();  // Outside the lock: waiters re-take it themselves.
}

void SleepGate::enter() {
    sync_.lock();
    while (closed_) {
        // The loop task closed the gate and is between the last check and the
        // sleep, unwatched: entering an operation here would wait for itself
        // forever (decision L3). A reboot with a breadcrumb beats silence.
        assert(tasks_.current() != loopTask_ && "loop task entered an operation at the closed gate");
        sync_.unlock();
        sync_.waitOpenSignal(kGateWaitSliceUs);  // Finite; re-check after it (L7).
        sync_.lock();
    }
    // Returns holding the lock: busy() is raised under it (decision J1).
}

void SleepGate::leave() {
    sync_.unlock();
}

bool SleepGate::isClosed() const {
    sync_.lock();
    const bool c = closed_;
    sync_.unlock();
    return c;
}

} // namespace ubisum
