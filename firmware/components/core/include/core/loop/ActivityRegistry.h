#pragma once
#include "core/loop/ActivitySource.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IHealthCounters.h"
#include "core/loop/ILock.h"
#include "core/loop/OperationKind.h"
#include <etl/intrusive_forward_list.h>
#include <cstdint>
#include <optional>

namespace ubisum {

// The registry of activity sources: an ETL intrusive list -- no heap, no
// copies; each source carries its own link and lives for the whole run (event
// loop spec 5.6). The loop walks the list without a lock: every add() happens in
// app_main before the loop; afterwards only the loop task walks it. A late
// add() would race the loop on the pointers, so it is refused (decision J16).
//
// The changes of the list (add, remove) and the "loop started" mark are under
// one lock (P5): once markLoopStarted() returned, no add() is half-way through
// a push. The lock is taken only at start-up and on destruction, never in a pass.
class ActivityRegistry {
public:
    ActivityRegistry(IFaultSink& faults, IHealthCounters& health, ILock& lock)
        : faults_(faults), health_(health), lock_(lock)
    {
    }

    ActivityRegistry(const ActivityRegistry&) = delete;
    ActivityRegistry& operator=(const ActivityRegistry&) = delete;

    // From ActivitySource::start(). A second registration would close the list
    // into a ring; a registration after the loop started would race it. Both
    // are recorded as ContractViolation and refused -- no reboot (I9, J16).
    // Returns whether the source is now in the list (P5).
    bool add(ActivitySource& s);

    // From ~ActivitySource(): takes a dead source out, so neither a walk nor the
    // list's own destructor touches it (P7). A no-op for a source not in the list.
    void remove(ActivitySource& s);

    // The first entry into runUntilSleep() calls this (J16).
    void markLoopStarted();

    bool anyBusy() const;

    // The only place that acts on layer 2 (decision G13): for an operation past
    // its deadline and not yet warned, marks it warned (and cancel-requested)
    // under the source's lock, then -- outside the lock -- calls
    // onOperationTimeout() and records OperationTimeout with the kind.
    void checkGuards(uint64_t nowUs);

    // An operation timed out and still running past the grace, counted from
    // the warning (P8): the forced planner turns it into OperationStuck (F15).
    std::optional<OperationKind> stuckOperation(uint64_t nowUs) const;

    // The next moment the forced planner must look at a busy operation: its
    // deadline, or after the warning the end of the grace (warning + 5 s, P8) --
    // never a past moment, so the loop does not spin through the window (K10).
    std::optional<uint64_t> nextGuardCheck() const;

private:
    IFaultSink&                                              faults_;
    IHealthCounters&                                         health_;
    ILock&                                                   lock_;   // add, remove, markLoopStarted (P5).
    etl::intrusive_forward_list<ActivitySource, ActivityLink> sources_;
    bool                                                     loopStarted_ = false;  // Under lock_.
};

} // namespace ubisum
