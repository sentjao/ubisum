#pragma once
#include "core/loop/IGateSync.h"
#include "core/loop/ITaskIdentity.h"

namespace ubisum {

// The operations gate (event loop spec 5.3, decision J1, J6, L3, L7).
//
// Analogy for .NET: a graceful server shutdown. First STOP ACCEPTING new
// requests, then check that the running ones finished, and only then stop.
//
// tryDeepSleep (Regular only) closes the gate before its last check. From then
// on no operation can start: enter() waits until the gate opens. Every operation
// raises busy() while holding the gate's lock (enter() returns with it held),
// and close() takes the same lock, so an operation either
//   1. entered before close() -- its busy() is visible to the last check, or
//   2. came after close()    -- it waits at the gate without touching its fact.
// There is no third case for operations.
//
// Built in app_main by the task that then runs the loop: that task is
// remembered as the loop task. The loop task must never enter an operation while
// the gate is closed -- it would wait for itself, unwatched (L3): asserted.
class SleepGate {
public:
    SleepGate(IGateSync& sync, const ITaskIdentity& tasks);

    SleepGate(const SleepGate&) = delete;
    SleepGate& operator=(const SleepGate&) = delete;

    // The last check is about to run (loop task).
    void close();
    // The sleep was cancelled: waiters proceed as usual.
    void open();

    // ActivitySource only. Returns with the gate's lock HELD: the caller raises
    // busy() and then calls leave(). Waits while closed, in finite slices; on a
    // timeout it re-checks and waits again -- it leaves only through an open
    // gate (L7).
    void enter();
    void leave();

    bool isClosed() const;

private:
    IGateSync&           sync_;
    const ITaskIdentity& tasks_;
    const TaskId         loopTask_;
    bool                 closed_ = false;  // Under sync_'s lock.
};

} // namespace ubisum
