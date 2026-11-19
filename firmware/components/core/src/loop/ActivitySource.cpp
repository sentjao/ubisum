#include "core/loop/ActivitySource.h"
#include "core/loop/ActivityRegistry.h"
#include <cassert>

namespace ubisum {

ActivitySource::ActivitySource(const ActivityDeps& deps, IOpLock& lock)
    : registry_(deps.registry), gate_(deps.gate), wake_(deps.wake),
      clock_(deps.clock), lock_(lock) {}

ActivitySource::~ActivitySource()
{
    registry_.remove(*this);
}

void ActivitySource::start(const ServiceStart& s) {
    if (!registry_.add(*this))
        return;  // Refused and recorded: a source the loop cannot see must not run (P5).
    onStart(s);
}

bool ActivitySource::busy() const {
    LockGuard g(lock_);
    return currentId_ != 0;
}

uint32_t ActivitySource::operationsStarted() const
{
    LockGuard g(lock_);
    return operationsStarted_;
}

void ActivitySource::requestCancel() {
    {
        LockGuard g(lock_);
        if (currentId_ != 0) cancelRequestedId_ = currentId_;
    }
    onCancelPendingOrder();  // Outside the lock (spec 5.6 contract).
}

bool ActivitySource::cancelRequested(OpToken t) const {
    LockGuard g(lock_);
    // Only the running operation can be "requested": a stale token is never.
    return t.id != 0 && t.id == currentId_ && cancelRequestedId_ == t.id;
}

OpToken ActivitySource::enterOperation(OperationKind kind, uint64_t limitUs) {
    gate_.enter();  // Waits while the gate is closed; returns holding its lock (J1).
    OpToken t;
    {
        LockGuard g(lock_);
        // One operation at a time: a nested runOperation's end would clear
        // busy() under the running body, and the loop could sleep in the middle
        // of it (decision L2). Only our code can break this: a reboot is right.
        assert(currentId_ == 0 && "nested runOperation on one source");
        t.id = nextId_++;
        if (nextId_ == 0) nextId_ = 1;   // 0 means "no operation".
        currentId_  = t.id;
        kind_       = kind;
        deadlineUs_ = clock_.nowMonotonicUs() + limitUs;
        ++operationsStarted_;
    }
    gate_.leave();  // busy() was raised under the gate's lock.
    // The loop may be waiting with no guard moment for this operation: it
    // recomputes its wait with this deadline now, not at a minutes-away limit
    // (P2). After both locks, as the end (J4).
    wake_.ring();
    return t;
}

void ActivitySource::exitOperation(OpToken t) {
    {
        LockGuard g(lock_);
        if (t.id == currentId_) currentId_ = 0;  // A stale token is a no-op.
    }
    wake_.ring();  // After the lock: the loop notices the end now (J4).
}

} // namespace ubisum
