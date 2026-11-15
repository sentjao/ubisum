#include "core/loop/ActivityRegistry.h"
#include "core/loop/LoopConfig.h"

namespace ubisum {

bool ActivityRegistry::add(ActivitySource& s)
{
    std::optional<ContractViolationKind> refused;
    {
        LockGuard g(lock_);
        if (loopStarted_)
        {
            refused = ContractViolationKind::RegistrationAfterLoopStart;  // J16
        }
        else if (s.ActivityLink::is_linked())
        {
            // Pushing a linked node again would close the list into a ring (ETL
            // would assert). Ours to handle, without a reboot (K11, I9).
            refused = ContractViolationKind::DoubleRegistration;
        }
        else
        {
            sources_.push_front(s);
        }
    }
    if (refused)
    {
        faults_.recordContract(*refused);  // Outside the lock: no call outward under it.
        return false;
    }
    return true;
}

void ActivityRegistry::remove(ActivitySource& s)
{
    bool afterLoopStart = false;
    {
        LockGuard g(lock_);
        if (!s.ActivityLink::is_linked())
            return;
        afterLoopStart = loopStarted_;
        // By address: ETL's remove(value) would need operator==, which a source
        // has no business defining.
        sources_.remove_if([&](const ActivitySource& x) { return &x == &s; });
    }
    if (afterLoopStart)
    {
        // The loop walks the list without a lock: this removal raced it. On the
        // board sources are static and never destroyed, so this is our bug.
        faults_.recordContract(ContractViolationKind::DestroyedAfterLoopStart);
    }
}

void ActivityRegistry::markLoopStarted()
{
    LockGuard g(lock_);
    loopStarted_ = true;
}

bool ActivityRegistry::anyBusy() const {
    for (const ActivitySource& s : sources_) {
        if (s.busy()) return true;
    }
    return false;
}

void ActivityRegistry::checkGuards(uint64_t nowUs) {
    for (ActivitySource& s : sources_) {
        bool          fire = false;
        OpToken       token;
        OperationKind kind = OperationKind::KeySearch;
        uint64_t      lateUs = 0;
        {
            LockGuard g(s.lock_);  // One snapshot of the source (K5, I3).
            if (s.currentId_ != 0 && nowUs >= s.deadlineUs_ && s.timedOutId_ != s.currentId_) {
                s.timedOutId_        = s.currentId_;
                s.timedOutAtUs_      = nowUs;  // The grace counts from here, not from the deadline (P8).
                s.cancelRequestedId_ = s.currentId_;
                token.id = s.currentId_;
                kind     = s.kind_;
                lateUs   = elapsedUs(nowUs, s.deadlineUs_);
                fire     = true;
            }
        }
        if (fire) {
            s.onOperationTimeout(token, kind);  // Outside the lock: may not block.
            faults_.record(FaultKind::OperationTimeout, static_cast<uint16_t>(kind));
            health_.noteGuardLateness(lateUs);  // How late the loop looked (P8).
        }
    }
}

std::optional<OperationKind> ActivityRegistry::stuckOperation(uint64_t nowUs) const {
    for (const ActivitySource& s : sources_) {
        LockGuard g(s.lock_);
        if (s.currentId_ != 0 && s.timedOutId_ == s.currentId_ &&
            elapsedUs(nowUs, s.timedOutAtUs_) >= kOperationGraceUs)
        {
            return s.kind_;
        }
    }
    return std::nullopt;
}

std::optional<uint64_t> ActivityRegistry::nextGuardCheck() const {
    std::optional<uint64_t> earliest;
    for (const ActivitySource& s : sources_) {
        LockGuard g(s.lock_);
        if (s.currentId_ == 0) continue;
        const uint64_t t = (s.timedOutId_ == s.currentId_) ? s.timedOutAtUs_ + kOperationGraceUs
                                                           : s.deadlineUs_;
        if (!earliest || t < *earliest) earliest = t;
    }
    return earliest;
}

} // namespace ubisum
