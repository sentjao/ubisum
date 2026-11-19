#pragma once
#include "core/IClock.h"
#include "core/loop/ILock.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/OpToken.h"
#include "core/loop/OperationKind.h"
#include "core/loop/ServiceStart.h"
#include "core/loop/SleepGate.h"
#include <etl/intrusive_links.h>
#include <cassert>
#include <cstdint>

namespace ubisum {

class ActivityRegistry;

// The link that puts a source into the registry's intrusive list (ETL): the
// list stores no copies and needs no heap -- each source carries its own link.
using ActivityLink = etl::forward_link<0>;

// What every activity source needs from the composition root. Bundled so a
// service's constructor stays short.
struct ActivityDeps {
    ActivityRegistry& registry;
    SleepGate&        gate;
    IWakeSignal&      wake;
    const IClock&     clock;
};

// A service or driver that runs operations (event loop spec 5.6; decisions I3,
// J1, J4, J5, J16, L2, L9).
//
// Analogy for .NET: BackgroundService + CancellationTokenSource. The base owns
// the life of an operation; a derived class writes only the body:
//
//     runOperation(OperationKind::BatteryCheck, 10'000'000, [&](OpToken t) {
//         if (!timers.consume(ServiceTimer::BatteryCheck)) return;
//         measure(t);
//         timers.arm(ServiceTimer::BatteryCheck, kRecheckPeriod);
//     });
//
// runOperation is the ONLY way to run an operation. The begin and the end are
// private, so the end cannot be forgotten (exceptions are off: every return
// from the body reaches exitOperation), and "put the event before the end" holds
// by the shape of the code. Entering passes the sleep gate (J1); the end rings
// the loop so it notices at once, not at the guard limit (J4).
//
// Contract: one operation at a time per source (nesting asserts, L2); no call
// outward under the lock; not from an ISR (FreeRTOS mutex).
//
// The base ActivityLink is the registry's bookkeeping, not part of the
// source's own interface; only ActivityRegistry touches it.
class ActivitySource : public ActivityLink {
public:
    // Takes the source out of the registry, so the registry never holds a dead
    // source (P7). On the board sources are static and never destroyed; after
    // the loop started a destruction is a ContractViolation.
    virtual ~ActivitySource();

    ActivitySource(const ActivitySource&) = delete;
    ActivitySource& operator=(const ActivitySource&) = delete;

    // Template method, sealed (like C# `sealed override`, J7): registers the
    // source, then calls onStart() with what the start tells every service.
    // All start() calls happen before the loop (J16); a forgotten registration
    // cannot happen. A refused registration (twice, or after the loop started)
    // is recorded and onStart() is NOT called: a source the loop cannot see
    // must not run (P5). The base keeps nothing of `s`.
    virtual void start(const ServiceStart& s) final;

    // An operation is running.
    bool busy() const;

    // How many operations this source has started. A change between two looks
    // means the source was busy in between, even if both looks saw it free (P4).
    // Compared for equality only, so the wrap of the counter is harmless.
    uint32_t operationsStarted() const;

    // The owner's own cancel (e.g. the machine left Check): asks the running
    // operation to stop AND drops an order not yet started (decision L9).
    void requestCancel();

protected:
    // The lock is created by the composition root BEFORE the source and passed
    // in like any dependency (P6). A derived class must not pass its own member:
    // members are built after the base, so the base would get a reference to an
    // object that does not exist yet (undefined behaviour, [class.cdtor]).
    ActivitySource(const ActivityDeps& deps, IOpLock& lock);

    // The service's own start: check its hardware, put its current state into
    // its port; on the recovery path, what s.recover asks of it.
    virtual void onStart(const ServiceStart& s) = 0;

    // Runs `body(OpToken)` as one operation guarded for limitUs (spec 12.2).
    template <class Body>
    void runOperation(OperationKind kind, uint64_t limitUs, Body&& body) {
        const OpToken t = enterOperation(kind, limitUs);
        body(t);
        exitOperation(t);
    }

    // Like token.IsCancellationRequested: the loop timed it out or the owner
    // cancelled. Poll between steps of the body.
    bool cancelRequested(OpToken t) const;

    // Optional: wake a body blocked in a wait. Called from the loop task
    // (checkGuards) after the lock is released; must not block and must NOT
    // enter an operation -- it runs on top of the current one (L2).
    virtual void onOperationTimeout(OpToken /*t*/, OperationKind /*kind*/) {}

    // Optional: drop a pending order bit that has not become an operation yet
    // (decision L9). Called by requestCancel() outside the lock.
    virtual void onCancelPendingOrder() {}

private:
    friend class ActivityRegistry;

    OpToken enterOperation(OperationKind kind, uint64_t limitUs);
    void    exitOperation(OpToken t);

    ActivityRegistry& registry_;
    SleepGate&        gate_;
    IWakeSignal&      wake_;
    const IClock&     clock_;
    IOpLock&          lock_;

    // All under lock_, read and written as one snapshot.
    uint32_t      currentId_ = 0;        // 0 = idle.
    uint32_t      nextId_ = 1;           // 0 is skipped on wrap.
    OperationKind kind_ = OperationKind::KeySearch;
    uint64_t      deadlineUs_ = 0;
    uint32_t      cancelRequestedId_ = 0;  // Operation asked to cancel (loop or owner).
    uint32_t      timedOutId_ = 0;         // Operation the loop timed out (for layer 2 / grace).
    uint64_t      timedOutAtUs_ = 0;       // When the guard said "time is up": the grace counts from here (P8).
    uint32_t      operationsStarted_ = 0;  // Bumped on every entry (P4).
};

} // namespace ubisum
