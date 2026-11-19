// The sleep gate and the last check before a regular sleep (event loop spec
// 5.3, 10, 15; decisions J1, J6, J13, L3, L4, L7, L8).
#include "core/loop/LastSleepCheck.h"
#include "core/loop/LoopConfig.h"
#include "core/loop/OpToken.h"
#include "core/loop/SleepGate.h"
#include "loop/ActivityRig.h"
#include "loop/FakeFaultSink.h"
#include "loop/FakeGateSync.h"
#include "loop/FakeLoopClock.h"
#include "loop/FakePorts.h"
#include "loop/FakeTaskIdentity.h"
#include "loop/FakeTimerSchedule.h"
#include "loop/HostGateSync.h"
#include "loop/HostLock.h"
#include "loop/HostWakeSignal.h"
#include "loop/TestSource.h"
#include "loop/ThreadTaskIdentity.h"
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

SleepPlan regularAt(std::optional<uint64_t> wakeAt) { return SleepPlan::regular(wakeAt, false, 0); }

struct CheckFix {
    ActivityRig      r;
    FakePorts        ports;
    FakeTimerSchedule timers;
    LastSleepCheck   check{r.gate, r.reg, ports, timers, r.clock};
};

}  // namespace

// --- SleepGate, single-threaded ----------------------------------------------

TEST(SleepGate, CloseAndOpen) {
    FakeGateSync sync;
    FakeTaskIdentity tasks;
    SleepGate gate{sync, tasks};
    EXPECT_FALSE(gate.isClosed());
    gate.close();
    EXPECT_TRUE(gate.isClosed());
    EXPECT_EQ(sync.clears, 1);
    gate.open();
    EXPECT_FALSE(gate.isClosed());
    EXPECT_EQ(sync.signals, 1);
}

// A wait at the closed gate times out, re-checks, and waits again; it leaves
// only through an open gate (L7).
TEST(SleepGate, TimeoutReChecksAndWaitsAgain) {
    FakeGateSync sync;
    FakeTaskIdentity tasks;           // the loop task (1) builds the gate
    SleepGate gate{sync, tasks};
    gate.close();
    tasks.id = 2;                     // a service task enters
    sync.onWait = [&] { if (sync.waits == 3) { tasks.id = 1; gate.open(); tasks.id = 2; } };
    gate.enter();
    gate.leave();
    EXPECT_EQ(sync.waits, 3);         // two timeouts, then the gate opened
    for (uint64_t t : sync.waitTimeouts) EXPECT_EQ(t, kGateWaitSliceUs);  // finite slices
}

// The loop task closed the gate and is unwatched until the sleep: an operation
// here would wait for itself forever. A reboot with a breadcrumb instead (L3).
TEST(SleepGateDeathTest, LoopTaskEnteringClosedGateAsserts) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    const auto loopEntersClosedGate = [] {
        FakeGateSync sync;
        FakeTaskIdentity tasks;
        SleepGate gate(sync, tasks);
        gate.close();
        gate.enter();                 // still the loop task
    };
    EXPECT_DEATH(loopEntersClosedGate(), "closed gate");
}

// --- SleepGate, two threads ---------------------------------------------------

// An operation that comes after close() waits at the gate WITHOUT touching its
// fact; when the sleep is cancelled it proceeds as usual (J1).
TEST(SleepGateThreads, OperationAfterCloseWaitsUntilOpen) {
    FakeFaultSink    faults;
    HostLock         regLock;
    ActivityRegistry reg{faults, faults, regLock};
    HostGateSync     sync;
    ThreadTaskIdentity tasks;
    SleepGate        gate{sync, tasks};
    HostWakeSignal   wake;
    FakeLoopClock        clock;
    ActivityDeps     deps{reg, gate, wake, clock};
    HostLock         srcLock;
    TestSource       src{deps, srcLock};
    src.start({});

    gate.close();
    std::atomic<bool> factTouched{false};
    std::thread service([&] {
        src.run(OperationKind::MotionRead, 1'000'000, [&](OpToken) { factTouched = true; });
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_FALSE(factTouched.load());     // waiting at the gate
    EXPECT_FALSE(reg.anyBusy());          // and not busy: it never got in
    gate.open();                           // the sleep was cancelled
    service.join();
    EXPECT_TRUE(factTouched.load());
}

// The loop waits with no guard moment (no operation was running when it
// computed its wait). An operation then starts in another task: its entry rings
// the loop, which recomputes its wait with this operation's deadline -- instead
// of sleeping to a minutes-away limit while the operation may hang (P2). The
// bound of the wait is long, so a lost ring would show as a timeout.
TEST(SleepGateThreads, OperationStartRingsTheWaitingLoop)
{
    FakeFaultSink      faults;
    HostLock           regLock;
    ActivityRegistry   reg{faults, faults, regLock};
    HostGateSync       sync;
    ThreadTaskIdentity tasks;
    SleepGate          gate{sync, tasks};
    HostWakeSignal     wake{std::chrono::seconds(5)};
    FakeLoopClock          clock;
    ActivityDeps       deps{reg, gate, wake, clock};
    HostLock           srcLock;
    TestSource         src{deps, srcLock};
    src.start({});

    std::thread loop([&] { wake.waitUntil(std::nullopt); });
    while (!wake.waiting)
    {
        std::this_thread::yield();
    }
    const auto started = std::chrono::steady_clock::now();
    std::atomic<bool> release{false};
    std::thread service([&]
    {
        src.run(OperationKind::MotionRead, 200'000, [&](OpToken)
        {
            while (!release)
            {
                std::this_thread::yield();   // "hangs" on the bus
            }
        });
    });
    loop.join();
    const auto waited = std::chrono::steady_clock::now() - started;
    EXPECT_TRUE(wake.wokeByRing.load());
    EXPECT_LT(waited, std::chrono::seconds(1));
    EXPECT_EQ(*reg.nextGuardCheck(), 200'000u);   // what the loop now waits for
    release = true;
    service.join();
}

// --- LastSleepCheck ---------------------------------------------------------

TEST(LastSleepCheck, AllClearKeepsGateClosed) {
    CheckFix f;
    f.timers.next = 10'000'000;
    EXPECT_TRUE(f.check.closeAndCheck(regularAt(10'000'000)));
    EXPECT_TRUE(f.r.gate.isClosed());
    f.check.reopen();                     // L4: a wake pin was already active
    EXPECT_FALSE(f.r.gate.isClosed());
}

// (1) busy is read first: an operation that entered before close() cancels (J1).
TEST(LastSleepCheck, BusySourceCancelsAndReopens) {
    CheckFix f;
    HostLock sLock;
    TestSource s{f.r.deps, sLock};
    s.start({});
    bool slept = true;
    s.run(OperationKind::BatteryCheck, 1'000'000, [&](OpToken) {
        slept = f.check.closeAndCheck(regularAt(std::nullopt));
    });
    EXPECT_FALSE(slept);
    EXPECT_FALSE(f.r.gate.isClosed());
}

TEST(LastSleepCheck, NonEmptyPortCancels) {
    CheckFix f;
    f.ports.preload(Event::createMotionStarted());
    EXPECT_FALSE(f.check.closeAndCheck(regularAt(std::nullopt)));
    EXPECT_FALSE(f.r.gate.isClosed());
}

// (3) "plan 12 h, a 5 min entry armed late" -> cancel (I6).
TEST(LastSleepCheck, EarlierDeadlineArmedLateCancels) {
    CheckFix f;
    f.timers.next = 300'000'000;                                    // 5 min
    EXPECT_FALSE(f.check.closeAndCheck(regularAt(43'200'000'000))); // plan: 12 h
}

// (3) a deadline that appeared while the plan had none -> cancel (J13).
TEST(LastSleepCheck, DeadlineAppearedWhenPlanHadNoneCancels) {
    CheckFix f;
    f.timers.next = 300'000'000;
    EXPECT_FALSE(f.check.closeAndCheck(regularAt(std::nullopt)));
}

// (4) the same tooSoonForDeepSleep as the planner (G4).
TEST(LastSleepCheck, TooSoonCancels) {
    CheckFix f;
    f.r.clock.now = 1'000'000;
    f.timers.next = 1'000'000 + kMinSleepUs / 2;
    EXPECT_FALSE(f.check.closeAndCheck(regularAt(1'000'000 + kMinSleepUs / 2)));
}

// The order of reads: busy first, then ports, then the deadline. Here the
// deadline read sees the gate already closed.
TEST(LastSleepCheck, GateIsClosedBeforeAnyRead) {
    CheckFix f;
    bool closedAtRead = false;
    f.timers.onRead = [&] { closedAtRead = f.r.gate.isClosed(); };
    f.check.closeAndCheck(regularAt(std::nullopt));
    EXPECT_TRUE(closedAtRead);
}
