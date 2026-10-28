#pragma once
#include "core/IClock.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/ILock.h"
#include "core/loop/IMachineTimers.h"
#include "core/loop/IServiceTimers.h"
#include "core/loop/ITaskIdentity.h"
#include "core/loop/ITimerSchedule.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/TimerTable.h"
#include "core/loop/TypeSetPort.h"
#include <array>
#include <cstdint>
#include <optional>

namespace ubisum {

struct TimerServiceDeps {
    TimerTableData&      data;    // RTC_DATA_ATTR on the board.
    ILock&               lock;    // The service's mutex.
    TypeSetPort&         port;    // The timer port.
    IWakeSignal&         wake;
    const IClock&        clock;   // The one clock of deadlines (F8, H3).
    IFaultSink&          faults;
    const ITaskIdentity& tasks;
};

// The timers of the machine and the periodic jobs of the services in one table
// (event loop spec 8, 5.7; decisions F3, G14, H3, I4, I6, J2, J3, L1, L5,
// L6). A source of events, like a sensor. The table is the single source of
// truth about deadlines.
//
// Lay-out of what expired (start(), layoutExpired()): in deadline order, Gnss
// before IncidentTx on a tie (HLD B.2), then by id.
//   - a machine entry not yet in the port -> into the timer port;
//   - a service entry not yet notified    -> its owner's onServiceTimerDue(),
//     called after the mutex is released.
// Both run on the loop task. While awake, nothing else lays out: the loop
// waits until nextLayoutDeadline() and lays out in its next pass, so a timer
// is noticed by the loop's own wait, not by a separate alarm.
//
// Waking the loop: an arm from another task (a service inside its own
// operation) rings the loop after the mutex, so a wait computed before that
// arm is cut short and the new deadline is taken into account. An arm from the
// loop task needs no ring: the loop computes its next wait after it.
//
// Untaken entries (checked in layoutExpired()):
//   - machine: not consumed for kStaleEntryUs after the first lay-out -- an
//     H2 violation (the loop takes an event within a pass, so 10 s in the port
//     is impossible otherwise);
//   - service: notified, and its owner FREE for kStaleEntryUs without a break
//     (freeSinceUs: the first moment the owner was seen free after the notice,
//     L1; restarted when the owner's operationsStarted() moved, P4).
//   -> StaleTimerEntry once (detail: entry id), the entry is dropped (J3).
//
// Who arms (I6): the loop task, or the owner inside its own operation. The loop
// task is the task that constructs this object -- app_main, which later runs
// the loop (L6) -- so arming before the loop is legal. A breach is recorded as
// ContractViolation(ArmOutsideLoopOrBusy) and the arm still happens.
//
// Lock order: this mutex -> the timer port's lock; this mutex -> an owner's
// operation lock (busy()). Owners, faults and the ring are called outside it.
class TimerService : public IMachineTimers,
                     public IServiceTimers,
                     public ITimerSchedule,
                     public ITimerLayout {
public:
    explicit TimerService(const TimerServiceDeps& deps);

    TimerService(const TimerService&) = delete;
    TimerService& operator=(const TimerService&) = delete;

    // app_main, before start(): the static owner of each job (I4 p.6).
    void bindOwner(ServiceTimer t, IServiceTimerSink& sink, const ActivitySource& owner);

    // Reset path (spec 6 step 7): the table is cleared explicitly.
    void clearOnResetPath();

    // Last among the services, before the machine starts (J10): lays out what
    // expired during the sleep. Runs on the loop task, before the loop.
    void start();

    // ITimerLayout -- the loop's line (J2). Reads the clock under the mutex (P1).
    void layoutExpired() override;
    std::optional<uint64_t> nextLayoutDeadline() const override;

    // IMachineTimers
    void arm(TimerType type, uint64_t delayUs) override;
    void cancel(TimerType type) override;
    void cancelAll() override;
    bool isArmed(TimerType type) const override;
    bool consume(TimerType type) override;

    // IServiceTimers
    void arm(ServiceTimer t, uint64_t delayUs) override;
    void cancel(ServiceTimer t) override;
    bool consume(ServiceTimer t) override;

    // ITimerSchedule
    std::optional<uint64_t> nextDeadline() const override;

private:
    // RAM-only notice state of one entry (L1, L5, L7). Lost with RAM on a
    // sleep: start() lays everything out again.
    struct Notice {
        std::optional<uint64_t> notifiedAtUs;  // Machine: first lay-out.
        bool                    notified = false;  // Service: owner told.
        std::optional<uint64_t> freeSinceUs;   // Service: owner first seen free after the notice.
        uint32_t                ownerStarts = 0; // Service: owner's operationsStarted() at freeSinceUs (P4).
    };
    struct Owner {
        IServiceTimerSink*    sink = nullptr;
        const ActivitySource* source = nullptr;
    };
    struct LayoutResult {
        bool         posted = false;
        uint32_t     notifyMask = 0;  // Bit per ServiceTimer.
    };

    LayoutResult layoutLocked(uint64_t nowUs);
    uint32_t     staleCheckLocked(uint64_t nowUs);  // Mask of entry ids dropped.
    void observeOwnerLocked(Notice& note, const ActivitySource* owner, uint64_t nowUs);
    bool isLaidOutLocked(TimerEntryId id) const;
    void finishLayout(const LayoutResult& r);
    void ringIfArmedFromAnotherTask();
    void resetNotice(TimerEntryId id) { notes_[id] = Notice{}; }
    bool armAllowed(std::optional<ServiceTimer> service) const;

    TimerTable           table_;
    TimerTableData&      data_;
    ILock&               lock_;
    TypeSetPort&         port_;
    IWakeSignal&         wake_;
    const IClock&        clock_;
    IFaultSink&          faults_;
    const ITaskIdentity& tasks_;
    const TaskId         loopTask_;

    std::array<Notice, kTimerEntryCount>  notes_{};
    std::array<Owner, kServiceTimerCount> owners_{};
};

} // namespace ubisum
