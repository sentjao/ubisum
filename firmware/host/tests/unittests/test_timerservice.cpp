// TimerService: the machine's timers and the services' periodic jobs in one
// table (event loop spec 5.7, 8, 15; decisions F3, G14, H3, I4, I6, J2, J3,
// J10, L1, L5, L6, L8). There is no alarm: the loop waits until
// nextLayoutDeadline() and lays out itself.
#include "core/loop/LoopConfig.h"
#include "core/loop/OpToken.h"
#include "core/loop/TimerService.h"
#include "core/loop/TimerTableData.h"
#include "loop/ActivityRig.h"
#include "loop/FakePortLock.h"
#include "loop/FakeTaskIdentity.h"
#include "loop/HostLock.h"
#include "loop/HostWakeSignal.h"
#include "loop/TestSource.h"
#include "loop/ThreadTaskIdentity.h"
#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

constexpr uint64_t kSec = 1'000'000;

// The power service as the owner of BatteryCheck: an activity source that
// receives the notice and runs the job inside an operation (spec 5.7).
class JobOwner : public TestSource, public IServiceTimerSink {
public:
    JobOwner(const ActivityDeps& deps, ILock& lock, IServiceTimers& timers)
        : TestSource(deps, lock), timers_(timers)
    {
    }
    int  due = 0;
    bool lastConsume = false;

    void onServiceTimerDue(ServiceTimer) override { ++due; }   // sets an order bit, never blocks

    // The service task runs the order (spec 5.7 code).
    void runJob(uint64_t periodUs = 300 * kSec, TaskId* task = nullptr, FakeTaskIdentity* tasks = nullptr) {
        run(OperationKind::BatteryCheck, 10 * kSec, [&](OpToken) {
            if (tasks && task) tasks->id = *task;   // the body runs in the service task
            lastConsume = timers_.consume(ServiceTimer::BatteryCheck);
            if (!lastConsume) return;               // stale or taken
            timers_.arm(ServiceTimer::BatteryCheck, periodUs);   // still busy
        });
        if (tasks) tasks->id = 1;
    }

private:
    IServiceTimers& timers_;
};

struct Fix {
    ActivityRig    r;
    TimerTableData data;
    HostLock       lock;
    FakePortLock   plock;
    TypeSetPort    port{plock};
    TimerService   ts{TimerServiceDeps{data, lock, port, r.wake, r.clock, r.faults, r.tasks}};
    HostLock       ownerLock;
    JobOwner       owner{r.deps, ownerLock, ts};

    Fix() {
        ts.bindOwner(ServiceTimer::BatteryCheck, owner, owner);
        ts.bindOwner(ServiceTimer::SessionRetry, owner, owner);
        owner.start({});
        ts.clearOnResetPath();
        ts.start();
    }
    int stale() const { return r.faults.count(FaultKind::StaleTimerEntry); }
};

}  // namespace

// --- the machine's timers ----------------------------------------------------

TEST(TimerService, MachineArmLayoutConsume) {
    Fix f;
    f.ts.arm(TimerType::Gnss, 1 * kSec);
    EXPECT_TRUE(f.ts.isArmed(TimerType::Gnss));
    EXPECT_EQ(*f.ts.nextLayoutDeadline(), 1 * kSec);
    EXPECT_EQ(*f.ts.nextDeadline(), 1 * kSec);

    f.r.clock.now = 1 * kSec;
    f.ts.layoutExpired();
    EXPECT_TRUE(f.port.contains(TimerType::Gnss));
    EXPECT_FALSE(f.ts.nextDeadline().has_value());   // held by the non-empty port
    EXPECT_FALSE(f.ts.nextLayoutDeadline().has_value());   // laid out: no longer ends a wait

    EXPECT_EQ(*f.port.take(), TimerType::Gnss);
    EXPECT_TRUE(f.ts.consume(TimerType::Gnss));
    EXPECT_FALSE(f.ts.isArmed(TimerType::Gnss));
    EXPECT_FALSE(f.ts.consume(TimerType::Gnss));     // a second notice is stale
}

// The loop waits until the earliest entry that still has to be laid out; a
// laid-out entry no longer counts.
TEST(TimerService, LayoutDeadlineIsTheEarliestEntryNotLaidOut) {
    Fix f;
    f.ts.arm(TimerType::Gnss, 1 * kSec);
    f.ts.arm(TimerType::Heartbeat, 5 * kSec);
    EXPECT_EQ(*f.ts.nextLayoutDeadline(), 1 * kSec);
    f.r.clock.now = 1 * kSec;
    f.ts.layoutExpired();
    EXPECT_EQ(*f.ts.nextLayoutDeadline(), 5 * kSec);
}

// The wait ended early (the tick clock runs ahead of IClock). The
// pass lays out nothing; the entry still ends the next wait, for the remainder.
TEST(TimerService, EarlyWakeLaysOutNothingAndKeepsTheDeadline) {
    Fix f;
    f.ts.arm(TimerType::Autosleep, 10 * kSec);
    f.r.clock.now = 6 * kSec;
    f.ts.layoutExpired();
    EXPECT_FALSE(f.port.nonEmpty());
    EXPECT_EQ(*f.ts.nextLayoutDeadline(), 10 * kSec);
}

// The wait ended a minute late against IClock (RC). The first pass after
// the deadline lays the entry out; nothing is dropped.
TEST(TimerService, LateWakeLosesNothing) {
    Fix f;
    f.ts.arm(TimerType::Heartbeat, 3600 * kSec);
    f.r.clock.now = 3600 * kSec + 60 * kSec;
    f.ts.layoutExpired();
    EXPECT_TRUE(f.port.contains(TimerType::Heartbeat));
    EXPECT_EQ(f.stale(), 0);
    EXPECT_EQ(*f.port.take(), TimerType::Heartbeat);
    EXPECT_TRUE(f.ts.consume(TimerType::Heartbeat));
    EXPECT_EQ(f.stale(), 0);
}

// Lay-out runs on the loop task: it never rings the loop.
TEST(TimerService, LayoutDoesNotRing) {
    Fix f;
    f.ts.arm(TimerType::Gnss, 1 * kSec);
    f.ts.arm(ServiceTimer::BatteryCheck, 1 * kSec);
    const int rings = f.r.wake.ringCount;
    f.r.clock.now = 1 * kSec;
    f.ts.layoutExpired();
    EXPECT_TRUE(f.port.contains(TimerType::Gnss));
    EXPECT_EQ(f.owner.due, 1);
    EXPECT_EQ(f.r.wake.ringCount, rings);
}

// An arm from the loop task needs no ring: the loop computes its next wait
// after it.
TEST(TimerService, ArmOnTheLoopTaskDoesNotRing) {
    Fix f;
    const int rings = f.r.wake.ringCount;
    f.ts.arm(TimerType::Gnss, 1 * kSec);
    f.ts.arm(ServiceTimer::BatteryCheck, 1 * kSec);
    EXPECT_EQ(f.r.wake.ringCount, rings);
}

// An arm from another task -- the owner inside its own operation -- rings the
// loop: the loop may wait until a moment computed before this arm.
TEST(TimerService, ArmFromAnotherTaskRingsTheLoop) {
    Fix f;
    f.ts.arm(TimerType::Heartbeat, 100 * kSec);
    f.owner.run(OperationKind::BatteryCheck, 10 * kSec, [&](OpToken) {
        f.r.tasks.id = 2;                            // the service task
        const int rings = f.r.wake.ringCount;
        f.ts.arm(ServiceTimer::BatteryCheck, 5 * kSec);   // earlier than the loop's wait
        EXPECT_EQ(f.r.wake.ringCount, rings + 1);
        f.r.tasks.id = 1;
    });
    EXPECT_EQ(*f.ts.nextLayoutDeadline(), 5 * kSec);
    EXPECT_EQ(f.r.faults.countContract(ContractViolationKind::ArmOutsideLoopOrBusy), 0);
}

// A cancel only moves the next lay-out later: an old, earlier wait ends once
// for nothing, harmlessly. No ring.
TEST(TimerService, CancelDoesNotRing) {
    Fix f;
    f.ts.arm(ServiceTimer::BatteryCheck, 5 * kSec);
    const int rings = f.r.wake.ringCount;
    f.r.tasks.id = 2;
    f.ts.cancel(ServiceTimer::BatteryCheck);
    f.r.tasks.id = 1;
    EXPECT_EQ(f.r.wake.ringCount, rings);
    EXPECT_FALSE(f.ts.nextLayoutDeadline().has_value());
}

TEST(TimerService, GnssBeforeIncidentTxOnATie) {
    Fix f;
    f.ts.arm(TimerType::IncidentTx, 1 * kSec);
    f.ts.arm(TimerType::Gnss, 1 * kSec);
    f.r.clock.now = 1 * kSec;
    f.ts.layoutExpired();
    EXPECT_EQ(*f.port.take(), TimerType::Gnss);
    EXPECT_EQ(*f.port.take(), TimerType::IncidentTx);
}

// The machine did not consume a Timer it was given (H2 broken): StaleTimerEntry
// once, detail = entry id, entry dropped.
TEST(TimerService, MachineEntryNotConsumedIsStale) {
    Fix f;
    f.ts.arm(TimerType::Gnss, 1 * kSec);
    f.r.clock.now = 1 * kSec;
    f.ts.layoutExpired();
    f.port.take();                                   // the loop took it; no consume
    f.r.clock.now = 1 * kSec + kStaleEntryUs + 1;
    f.ts.layoutExpired();
    ASSERT_EQ(f.stale(), 1);
    EXPECT_EQ(f.r.faults.records.back().detail, entryId(TimerType::Gnss));
    EXPECT_FALSE(f.ts.isArmed(TimerType::Gnss));
    f.r.clock.now = f.r.clock.now + kSec;
    f.ts.layoutExpired();
    EXPECT_EQ(f.stale(), 1);                         // once
}

TEST(TimerService, CancelAllTouchesOnlyMachineEntries) {
    Fix f;
    f.ts.arm(TimerType::Heartbeat, 100 * kSec);
    f.ts.arm(ServiceTimer::BatteryCheck, 300 * kSec);
    f.ts.cancelAll();
    EXPECT_FALSE(f.ts.isArmed(TimerType::Heartbeat));
    EXPECT_EQ(*f.ts.nextDeadline(), 300 * kSec);
}

// --- the services' jobs --------------------------------------------------------

// Notified once (merged) outside the mutex; the expired entry keeps the deadline
// in the past until consume() (I4, I6); the owner runs the job inside an
// operation and re-arms at the end (now + period).
TEST(TimerService, JobNotifiedOnceThenRunInsideOperation) {
    Fix f;
    f.ts.arm(ServiceTimer::BatteryCheck, 300 * kSec);
    f.r.clock.now = 300 * kSec;
    f.ts.layoutExpired();
    f.ts.layoutExpired();                            // a second pass, same expiry
    EXPECT_EQ(f.owner.due, 1);                       // merged (I4 p.5)
    EXPECT_EQ(*f.ts.nextDeadline(), 300 * kSec);     // still counts: blocks sleep

    TaskId service = 2;
    f.owner.runJob(300 * kSec, &service, &f.r.tasks);
    EXPECT_TRUE(f.owner.lastConsume);
    EXPECT_EQ(*f.ts.nextDeadline(), 600 * kSec);     // re-armed at the end: now + period
    EXPECT_EQ(f.r.faults.countContract(ContractViolationKind::ArmOutsideLoopOrBusy), 0);  // owner was busy

    f.r.clock.now = 600 * kSec;
    f.ts.layoutExpired();
    EXPECT_EQ(f.owner.due, 2);                       // the next period is notified afresh
}

// Two notices of one expiry -> one run: the second consume() is false.
TEST(TimerService, SecondConsumeIsFalse) {
    Fix f;
    f.ts.arm(ServiceTimer::BatteryCheck, 1 * kSec);
    f.r.clock.now = 1 * kSec;
    f.ts.layoutExpired();
    f.owner.runJob();
    EXPECT_TRUE(f.owner.lastConsume);
    f.owner.runJob();
    EXPECT_FALSE(f.owner.lastConsume);
}

// The owner was told and stays FREE past kStaleEntryUs: its bug. StaleTimerEntry
// once, the entry dropped, so a past deadline does not block sleep forever (J3).
TEST(TimerService, FreeOwnerThatDoesNotTakeIsStale) {
    Fix f;
    f.ts.arm(ServiceTimer::BatteryCheck, 1 * kSec);
    f.r.clock.now = 1 * kSec;
    f.ts.layoutExpired();              // notified; owner free -> freeSince = now
    f.r.clock.now = 1 * kSec + kStaleEntryUs;   // exactly the limit: not yet
    f.ts.layoutExpired();
    EXPECT_EQ(f.stale(), 0);
    f.r.clock.now = 1 * kSec + kStaleEntryUs + 1;
    f.ts.layoutExpired();
    ASSERT_EQ(f.stale(), 1);
    EXPECT_EQ(f.r.faults.records.back().detail, entryId(ServiceTimer::BatteryCheck));
    EXPECT_FALSE(f.ts.nextDeadline().has_value());
}

// L1: XTRA-like case. The owner is busy with another operation for 90 s; there
// are NO loop passes meanwhile (J14). The first pass after its end sees it free
// for the first time: no fault, and the owner takes the entry.
TEST(TimerService, BusyOwnerWithoutPassesIsNotStale) {
    Fix f;
    f.ts.arm(ServiceTimer::BatteryCheck, 1 * kSec);
    f.owner.run(OperationKind::Session, 120 * kSec, [&](OpToken) {
        f.r.clock.now = 1 * kSec;
        f.ts.layoutExpired();                        // the loop's wait ended at the job's deadline
        EXPECT_EQ(f.owner.due, 1);                   // notified while the owner is busy
        EXPECT_FALSE(f.ts.nextLayoutDeadline().has_value());   // no wake every tick
        EXPECT_EQ(*f.ts.nextDeadline(), 1 * kSec);   // but it still blocks sleep
        f.r.clock.now = 91 * kSec;                   // 90 s of Session, no passes
    });
    f.ts.layoutExpired();               // the pass rung by the end of Session
    EXPECT_EQ(f.stale(), 0);
    f.owner.runJob();
    EXPECT_TRUE(f.owner.lastConsume);
    EXPECT_EQ(f.stale(), 0);
}

// An entry the owner was not told about is never dropped (J2).
TEST(TimerService, NotNotifiedEntryIsNeverStale) {
    Fix f;
    f.ts.arm(ServiceTimer::BatteryCheck, 1 * kSec);
    f.r.clock.now = 1 * kSec + 60 * kSec;            // the wait ended a minute late
    f.ts.layoutExpired();               // first notice now
    EXPECT_EQ(f.stale(), 0);
    EXPECT_EQ(f.owner.due, 1);
}

// L5: re-arming a notified entry clears the notice; the new expiry is notified.
TEST(TimerService, ReArmClearsTheNotice) {
    Fix f;
    f.ts.arm(ServiceTimer::BatteryCheck, 1 * kSec);
    f.r.clock.now = 1 * kSec;
    f.ts.layoutExpired();
    EXPECT_EQ(f.owner.due, 1);
    f.ts.arm(ServiceTimer::BatteryCheck, 120 * kSec);  // SET_CONFIG from the loop task
    f.r.clock.now = f.r.clock.now + kStaleEntryUs + 1;
    f.ts.layoutExpired();
    EXPECT_EQ(f.stale(), 0);                         // the new entry is not stale
    f.r.clock.now = 121 * kSec;
    f.ts.layoutExpired();
    EXPECT_EQ(f.owner.due, 2);
}

// I6 / L6: the loop task arms freely (also before the loop: app_main is the same
// task); another task arms a job only inside its owner's operation.
TEST(TimerService, ArmOutsideLoopOrBusyIsRecorded) {
    Fix f;
    f.ts.arm(TimerType::Heartbeat, 10 * kSec);       // loop task
    f.ts.arm(ServiceTimer::BatteryCheck, 10 * kSec); // loop task
    EXPECT_EQ(f.r.faults.countContract(ContractViolationKind::ArmOutsideLoopOrBusy), 0);

    f.r.tasks.id = 7;                                // some other task, owner free
    const int rings = f.r.wake.ringCount;
    f.ts.arm(ServiceTimer::BatteryCheck, 20 * kSec);
    f.ts.arm(TimerType::Gnss, 20 * kSec);
    EXPECT_EQ(f.r.faults.countContract(ContractViolationKind::ArmOutsideLoopOrBusy), 2);
    EXPECT_TRUE(f.ts.isArmed(TimerType::Gnss));      // the arm still happens
    EXPECT_EQ(f.r.wake.ringCount, rings + 2);        // and the loop still hears of it
    f.r.tasks.id = 1;
}

// --- start, sleep, reset ---------------------------------------------------------

// After a deep sleep RAM is gone, the table (RTC) is not: a new TimerService
// over the same data lays out what expired during the sleep. This is also why a
// lay-out between the last check and the sleep loses nothing (L8): lay-out
// does not touch the table.
TEST(TimerService, StartLaysOutWhatExpiredDuringSleep) {
    Fix before;
    before.ts.arm(TimerType::Heartbeat, 100 * kSec);
    before.ts.arm(ServiceTimer::BatteryCheck, 50 * kSec);
    before.r.clock.now = 100 * kSec;
    before.ts.layoutExpired();                       // laid out into a port that RAM will lose

    ActivityRig r;
    r.clock.now = 200 * kSec;                        // woke later
    HostLock lock; FakePortLock plock; TypeSetPort port{plock};
    TimerService ts{TimerServiceDeps{before.data, lock, port, r.wake, r.clock, r.faults, r.tasks}};
    HostLock ownerLock;
    JobOwner owner{r.deps, ownerLock, ts};
    ts.bindOwner(ServiceTimer::BatteryCheck, owner, owner);
    ts.bindOwner(ServiceTimer::SessionRetry, owner, owner);
    owner.start({});
    ts.start();                                      // last among the services (J10)
    EXPECT_TRUE(port.contains(TimerType::Heartbeat));
    EXPECT_EQ(owner.due, 1);
    EXPECT_EQ(*ts.nextDeadline(), 50 * kSec);        // the notified job still blocks sleep
}

TEST(TimerService, ForeignFormatReadsAsEmpty) {
    Fix f;
    f.ts.arm(TimerType::Heartbeat, 100 * kSec);
    f.data.formatVersion = 1;                        // written by an older firmware
    ActivityRig r;
    HostLock lock; FakePortLock plock; TypeSetPort port{plock};
    TimerService ts{TimerServiceDeps{f.data, lock, port, r.wake, r.clock, r.faults, r.tasks}};
    HostLock ownerLock;
    JobOwner owner{r.deps, ownerLock, ts};
    ts.bindOwner(ServiceTimer::BatteryCheck, owner, owner);
    ts.bindOwner(ServiceTimer::SessionRetry, owner, owner);
    ts.start();
    EXPECT_FALSE(ts.isArmed(TimerType::Heartbeat));
    EXPECT_EQ(f.data.formatVersion, kTimerTableFormat);
}

// A2b review, M2: format 2 is the table before TimerType::FaultReport. Its
// first service entry (BatteryCheck) sat where FaultReport sits now; read
// shifted, an old battery job would fire as a fault report. Format 2 must read
// as empty, like any foreign format.
TEST(TimerService, FormatTwoBeforeTheFaultReportTimerReadsAsEmpty)
{
    Fix f;
    f.data.entries[entryId(TimerType::FaultReport)] = TimerEntry{100 * kSec, true};  // old BatteryCheck
    f.data.formatVersion = 2;
    ActivityRig r;
    HostLock lock; FakePortLock plock; TypeSetPort port{plock};
    TimerService ts{TimerServiceDeps{f.data, lock, port, r.wake, r.clock, r.faults, r.tasks}};
    HostLock ownerLock;
    JobOwner owner{r.deps, ownerLock, ts};
    ts.bindOwner(ServiceTimer::BatteryCheck, owner, owner);
    ts.bindOwner(ServiceTimer::SessionRetry, owner, owner);
    ts.start();
    EXPECT_FALSE(ts.isArmed(TimerType::FaultReport));
    EXPECT_EQ(f.data.formatVersion, kTimerTableFormat);
}

TEST(TimerService, ResetPathClearsTheTable) {
    Fix f;
    f.ts.arm(TimerType::Heartbeat, 100 * kSec);
    f.ts.arm(ServiceTimer::BatteryCheck, 100 * kSec);
    f.ts.clearOnResetPath();
    EXPECT_FALSE(f.ts.nextDeadline().has_value());
    EXPECT_FALSE(f.ts.nextLayoutDeadline().has_value());
}

// --- review-3 (P1, P3, P4) -------------------------------------------------------

// P1: a notice moment newer than the moment of the check must not wrap into
// "584 000 years ago". The service now reads its own clock under its mutex, so
// this cannot happen by order; elapsedUs() is the insurance tested here by
// moving the fake clock back.
TEST(TimerService, NoticeNewerThanTheCheckIsNotStale)
{
    Fix f;
    f.ts.arm(TimerType::Gnss, 1 * kSec);
    f.r.clock.now = 1 * kSec + 3'000;               // a lay-out at 1.003 s
    f.ts.layoutExpired();
    ASSERT_TRUE(f.port.contains(TimerType::Gnss));
    f.r.clock.now = 1 * kSec;                        // a check with an older moment
    f.ts.layoutExpired();
    EXPECT_EQ(f.stale(), 0);
    EXPECT_TRUE(f.ts.isArmed(TimerType::Gnss));      // still there for consume()
}

TEST(TimerService, ElapsedIsNeverNegative)
{
    EXPECT_EQ(elapsedUs(5, 3), 2u);
    EXPECT_EQ(elapsedUs(3, 5), 0u);
}

// The pass lays out at deadline - 60 ms, outside the 50 ms tolerance:
// nothing. The pass then takes 15 ms; when the loop asks for its wait, the
// entry counts as expired by the tolerance (deadline - 45 ms -- still 45 ms
// ahead on the clock, not in the past) but is not laid out. It must still end
// the wait, or nothing would wake the loop for it. A deadline truly in the
// past is the next test.
TEST(TimerService, EntryRipeningAfterTheLayoutStillEndsTheWait)
{
    Fix f;
    f.ts.arm(TimerType::Autosleep, 10 * kSec);
    f.r.clock.now = 10 * kSec - 60'000;
    f.ts.layoutExpired();
    EXPECT_FALSE(f.port.contains(TimerType::Autosleep));
    f.r.clock.now = 10 * kSec - 45'000;              // ripened within the tolerance
    ASSERT_TRUE(f.ts.nextLayoutDeadline().has_value());
    EXPECT_EQ(*f.ts.nextLayoutDeadline(), 10 * kSec);
    f.ts.layoutExpired();                            // the pass that wait ends in
    EXPECT_TRUE(f.port.contains(TimerType::Autosleep));
    EXPECT_FALSE(f.ts.nextLayoutDeadline().has_value());
}

// P4: told while free at 1 s; at 9 s the owner runs an operation that does not
// take the entry (e.g. a Session), and no pass sees it busy. At 12 s both looks
// saw it free -- but it started an operation in between, so the free count
// starts again at 12 s: no false StaleTimerEntry.
TEST(TimerService, OwnerBusyBetweenTwoLooksRestartsTheFreeCount)
{
    Fix f;
    f.ts.arm(ServiceTimer::BatteryCheck, 1 * kSec);
    f.r.clock.now = 1 * kSec;
    f.ts.layoutExpired();                            // notified; owner free -> count from 1 s
    f.r.clock.now = 9 * kSec;
    f.owner.run(OperationKind::Session, 10 * kSec, [](OpToken) {});   // no pass meanwhile
    f.r.clock.now = 12 * kSec;
    f.ts.layoutExpired();
    EXPECT_EQ(f.stale(), 0);                         // count restarted at 12 s
    f.r.clock.now = 12 * kSec + kStaleEntryUs;
    f.ts.layoutExpired();
    EXPECT_EQ(f.stale(), 0);                         // exactly the limit: not yet
    f.r.clock.now = 12 * kSec + kStaleEntryUs + 1;
    f.ts.layoutExpired();
    EXPECT_EQ(f.stale(), 1);                         // truly free 10 s without taking: its bug
}

// An entry not laid out stays in the wait however long ago its deadline was:
// a deadline in the past is no reason to drop it. Only a lay-out removes it.
// The query reads no clock, so it cannot filter by "now".
TEST(TimerService, LongOverdueEntryNotLaidOutStillEndsTheWait)
{
    Fix f;
    f.ts.arm(TimerType::Gnss, kSec);
    f.r.clock.now = 86400 * kSec;                    // a day late, no pass in between
    const int reads = f.r.clock.reads.load();
    EXPECT_EQ(f.ts.nextLayoutDeadline(), std::optional<uint64_t>{kSec});
    EXPECT_EQ(f.r.clock.reads.load(), reads);
}

// --- an arm from another task against the loop's wait, on real threads ------

namespace {

// The latching wake signal of the host, with a long bound: a lost ring shows
// as wokeByRing == false, not as a hang.
class LatchedWake : public HostWakeSignal {
public:
    LatchedWake() : HostWakeSignal(std::chrono::seconds(2)) {}
};

// Holds the producer inside ring() until the test releases it, so the loop
// can read the table between the ring and the end of arm().
class ProducerHeldInRing : public IWakeSignal {
public:
    HostWakeSignal latch{std::chrono::seconds(2)};
    std::atomic<bool> timedOut{false};

    void ring() override
    {
        latch.ring();
        std::unique_lock<std::mutex> guard(mutex_);
        if (!released_.wait_for(guard, std::chrono::seconds(2), [&] { return proceed_; }))
        {
            timedOut = true;
        }
    }

    void waitUntil(std::optional<uint64_t> target) override
    {
        latch.waitUntil(target);
    }

    void releaseProducer()
    {
        {
            std::lock_guard<std::mutex> guard(mutex_);
            proceed_ = true;
        }
        released_.notify_one();
    }

private:
    std::mutex mutex_;
    std::condition_variable released_;
    bool proceed_ = false;
};

// A timer service whose task identity is the real thread. Its own wake signal
// is used only by the timer service, so the owner's operation rings (on its
// separate signal) cannot hide a missing arm ring.
template<class Wake>
struct ThreadedFix {
    ActivityRig        r;
    ThreadTaskIdentity tasks;
    TimerTableData     data;
    HostLock           lock;
    FakePortLock       plock;
    TypeSetPort        port{plock};
    Wake               wake;
    TimerService       ts{TimerServiceDeps{data, lock, port, wake, r.clock, r.faults, tasks}};
    HostLock           ownerLock;
    JobOwner           owner{r.deps, ownerLock, ts};

    ThreadedFix()
    {
        ts.bindOwner(ServiceTimer::BatteryCheck, owner, owner);
        ts.bindOwner(ServiceTimer::SessionRetry, owner, owner);
        owner.start({});
        ts.clearOnResetPath();
        ts.start();
    }

    // The owner arms its job inside its own operation, on the calling thread.
    void armFromOwner(uint64_t delayUs)
    {
        owner.run(OperationKind::BatteryCheck, 10 * kSec, [&](OpToken)
        {
            ts.arm(ServiceTimer::BatteryCheck, delayUs);
        });
    }
};

}  // namespace

// The service arms before the loop starts its wait: the ring is latched and
// that wait ends at once.
TEST(TimerService, ArmFromAnotherTaskBeforeTheWaitIsLatched)
{
    for (const uint64_t delay : {uint64_t{0}, 5 * kSec})
    {
        for (int i = 0; i < 8; ++i)
        {
            SCOPED_TRACE(i);
            ThreadedFix<LatchedWake> f;
            const std::optional<uint64_t> oldTarget = f.ts.nextLayoutDeadline();
            ASSERT_FALSE(oldTarget.has_value());
            std::thread producer([&] { f.armFromOwner(delay); });
            producer.join();
            f.wake.waitUntil(oldTarget);
            EXPECT_TRUE(f.wake.wokeByRing);
            EXPECT_EQ(f.ts.nextLayoutDeadline(), std::optional<uint64_t>{delay});
            EXPECT_EQ(f.r.faults.countContract(ContractViolationKind::ArmOutsideLoopOrBusy), 0);
        }
    }
}

// The service arms while the loop already waits: the ring wakes it.
TEST(TimerService, ArmFromAnotherTaskWhileTheLoopWaitsWakesIt)
{
    for (int i = 0; i < 8; ++i)
    {
        SCOPED_TRACE(i);
        ThreadedFix<LatchedWake> f;
        const std::optional<uint64_t> oldTarget = f.ts.nextLayoutDeadline();
        std::atomic<bool> sawTheWait{false};
        std::thread producer([&]
        {
            const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            while (!f.wake.waiting && std::chrono::steady_clock::now() < limit)
            {
                std::this_thread::yield();
            }
            sawTheWait = f.wake.waiting.load();
            if (sawTheWait)
            {
                f.armFromOwner(5 * kSec);
            }
        });
        f.wake.waitUntil(oldTarget);
        producer.join();
        EXPECT_TRUE(sawTheWait);
        EXPECT_TRUE(f.wake.wokeByRing);
        EXPECT_EQ(f.ts.nextLayoutDeadline(), std::optional<uint64_t>{5 * kSec});
    }
}

// The entry is in the table before the ring: a loop woken by the ring, reading
// the table while the producer is still inside ring(), sees the new deadline.
TEST(TimerService, ArmIsInTheTableBeforeItsRing)
{
    ThreadedFix<ProducerHeldInRing> f;
    const std::optional<uint64_t> oldTarget = f.ts.nextLayoutDeadline();
    std::thread producer([&] { f.armFromOwner(5 * kSec); });
    f.wake.waitUntil(oldTarget);
    const std::optional<uint64_t> seen = f.ts.nextLayoutDeadline();
    f.wake.releaseProducer();
    producer.join();
    EXPECT_TRUE(f.wake.latch.wokeByRing);
    EXPECT_FALSE(f.wake.timedOut);
    EXPECT_EQ(seen, std::optional<uint64_t>{5 * kSec});
}
