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
    const IClock&        clock;   // The one monotonic clock all deadlines are measured on.
    IFaultSink&          faults;
    const ITaskIdentity& tasks;
};

// The timers of the machine and the periodic jobs of the services in one
// table. A source of events, like a sensor. The table is the single source of
// truth about deadlines.
//
// Lay-out of what expired (start(), layoutExpired()): in deadline order, Gnss
// before IncidentTx on a tie (the position goes out before the incident
// message that carries it), then by id.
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
//   - machine: not consumed for kStaleEntryUs after the first lay-out. The
//     machine consumes every Timer event in the handle() that takes it, and the
//     loop takes an event within a pass, so 10 s in the port means a bug;
//   - service: notified, and its owner FREE for kStaleEntryUs without a break
//     (freeSinceUs: the first moment the owner was seen free after the notice;
//     restarted when the owner's operationsStarted() moved, because an
//     operation in between means the owner was not idle).
//   -> StaleTimerEntry once (detail: entry id), the entry is dropped, so a
//     broken owner cannot keep the device awake.
//
// Who arms: the loop task, or the owner inside its own operation. The loop
// task is the task that constructs this object -- app_main, which later runs
// the loop -- so arming before the loop is legal. A breach is recorded as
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

    // app_main, before start(): the static owner of each job.
    void bindOwner(ServiceTimer t, IServiceTimerSink& sink, const ActivitySource& owner);

    // Reset path: the table is cleared explicitly, nothing survives a reset.
    void clearOnResetPath();

    // Last among the services, before the machine starts, so every owner is
    // ready for its notice: lays out what expired during the sleep. Runs on
    // the loop task, before the loop.
    void start();

    // ITimerLayout -- the loop's line in every pass. Reads the clock under the
    // mutex, so no stored notice moment is newer than the moment of the check.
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
    // RAM-only notice state of one entry. Lost with RAM on a sleep: start()
    // lays everything out again.
    struct Notice {
        std::optional<uint64_t> notifiedAtUs;  // Machine: first lay-out.
        bool                    notified = false;  // Service: owner told.
        std::optional<uint64_t> freeSinceUs;   // Service: owner first seen free after the notice.
        uint32_t                ownerStarts = 0; // Service: owner's operationsStarted() at freeSinceUs.
    };
    struct Owner {
        IServiceTimerSink*    sink = nullptr;
        const ActivitySource* source = nullptr;
    };
    struct LayoutResult {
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
