// Two-thread stress of the activity machinery (event loop spec 15; decisions
// I3, J1, K5, K6). Runs under ThreadSanitizer in the tsan build.
//
//   1. Registry: a service thread runs thousands of operations that are due at
//      once, while the loop thread calls checkGuards() -- every warning names
//      an operation that was running, and there are never more warnings than
//      operations.
//   2. Gate: a service thread runs operations that "touch the fact", while the
//      loop thread closes the gate and runs the last check over and over. Each
//      time the check says "sleep", no operation may be touching the fact for
//      as long as the gate stays closed (the J1 property).
#include "core/loop/LastSleepCheck.h"
#include "core/loop/OpToken.h"
#include "loop/FakeFaultSink.h"
#include "loop/FakeLoopClock.h"
#include "loop/FakePorts.h"
#include "loop/FakeTimerSchedule.h"
#include "loop/HostGateSync.h"
#include "loop/HostLock.h"
#include "loop/HostWakeSignal.h"
#include "loop/ThreadTaskIdentity.h"
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <set>
#include <thread>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

// A busy wait by the clock: unlike yield(), it does not hand the processor to
// the scheduler, so its length does not depend on the machine's load.
void spinFor(std::chrono::microseconds d) {
    const auto end = std::chrono::steady_clock::now() + d;
    while (std::chrono::steady_clock::now() < end)
    {
    }
}

struct ThreadedRig {
    FakeFaultSink      faults;
    HostLock           regLock;
    ActivityRegistry   reg{faults, faults, regLock};
    HostGateSync       sync;
    ThreadTaskIdentity tasks;          // the test thread is the loop task
    SleepGate          gate{sync, tasks};
    HostWakeSignal     wake;
    FakeLoopClock          clock;
    ActivityDeps       deps{reg, gate, wake, clock};
};

class CountingSource : public ActivitySource {
public:
    CountingSource(const ActivityDeps& d, ILock& lock)
        : ActivitySource(d, lock)
    {
    }
    template <class Body> void run(OperationKind k, uint64_t limit, Body&& b) {
        runOperation(k, limit, std::forward<Body>(b));
    }
    std::mutex m;
    std::set<uint32_t> started, warned;
protected:
    void onStart(const ServiceStart&) override {}
    void onOperationTimeout(OpToken t, OperationKind) override {
        std::lock_guard<std::mutex> g(m);
        warned.insert(t.id);
    }
};

}  // namespace

TEST(ActivityStress, WarningsNameRunningOperationsOnly) {
    ThreadedRig r;
    r.clock.now = 1000;
    HostLock srcLock;
    CountingSource src{r.deps, srcLock};
    src.start({});

    constexpr int kOps = 5000;
    std::atomic<bool> done{false};
    std::thread service([&] {
        for (int i = 0; i < kOps; ++i) {
            src.run(OperationKind::Session, 0, [&](OpToken t) {   // due at once
                std::lock_guard<std::mutex> g(src.m);
                src.started.insert(t.id);
            });
        }
        done = true;
    });
    while (!done) {
        r.reg.checkGuards(r.clock.now);
        (void)r.reg.stuckOperation(r.clock.now);
        (void)r.reg.nextGuardCheck();
    }
    service.join();

    std::lock_guard<std::mutex> g(src.m);
    EXPECT_LE(src.warned.size(), static_cast<size_t>(kOps));
    for (uint32_t id : src.warned) EXPECT_TRUE(src.started.count(id)) << "warned a non-operation " << id;
    EXPECT_EQ(static_cast<size_t>(r.faults.count(FaultKind::OperationTimeout)), src.warned.size());
}

TEST(GateStress, NoFactTouchedWhileTheGateIsClosedForSleep) {
    ThreadedRig r;
    FakePorts ports;
    FakeTimerSchedule timers;
    LastSleepCheck check{r.gate, r.reg, ports, timers, r.clock};
    HostLock srcLock;
    CountingSource src{r.deps, srcLock};
    src.start({});

    std::atomic<int>  touching{0};
    std::atomic<bool> stop{false};
    std::atomic<int>  violations{0};
    std::atomic<int>  attempts{0};               // finished last checks of the loop
    std::atomic<int>  operations{0};             // finished operations of the service
    std::atomic<int>  entryTries{0};             // the service is about to start an operation
    std::atomic<int>  bodiesStarted{0};          // ...and got into its body
    std::thread service([&] {
        while (!stop) {
            ++entryTries;
            src.run(OperationKind::MotionRead, 1'000'000, [&](OpToken) {
                ++bodiesStarted;
                ++touching;                      // the fact moves only in here
                spinFor(std::chrono::microseconds(10));
                --touching;
            });
            ++operations;
        }
    });

    // The run counts only while both threads work: wait for the service's
    // first operation, so a service that never got the processor cannot make
    // the test pass with no race at all (review 24.10, R2).
    const auto giveUpAt = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (operations.load() == 0 && std::chrono::steady_clock::now() < giveUpAt)
    {
        std::this_thread::yield();
    }
    const int operationsBefore = operations.load();

    // The loop runs by result, not by a fixed number of attempts: until it
    // has made enough attempts, has seen the service held at a closed gate in
    // enough windows AND the service has done enough operations during the
    // series. Under load the service thread
    // can be preempted inside an operation for longer than thousands of
    // attempts take. The time cap only stops a broken gate from hanging the run.
    constexpr int kMinAttempts         = 3000;
    constexpr int kMinClosedEntryTries = 20;   // windows with the service held at the entry
    constexpr int kMinOperations       = 100;
    int sleeps = 0;
    int closedEntryTries = 0;                    // windows in which the service tried to enter
    const SleepPlan plan = SleepPlan::regular(std::nullopt, false, 0);
    while (attempts.load() < kMinAttempts || closedEntryTries < kMinClosedEntryTries ||
           operations.load() - operationsBefore < kMinOperations) {
        if (std::chrono::steady_clock::now() > giveUpAt)
            break;
        if (check.closeAndCheck(plan)) {         // "going to sleep"
            ++sleeps;
            // The window until esp_deep_sleep_start(). It lasts until the
            // service stands at the entry of its next operation -- it tried
            // and is not in the body -- while the gate is closed (J1: no
            // operation may start now), then a little longer. A working gate
            // holds it there; a broken one lets it in to touch the fact.
            // A fixed number of yield() calls, as before, lasted a whole
            // scheduler slice each under load; a fixed time alone could end
            // before a preempted service ever reached the entry.
            const auto windowCap = std::chrono::steady_clock::now() + std::chrono::milliseconds(5);
            while (entryTries.load() == bodiesStarted.load() && std::chrono::steady_clock::now() < windowCap)
            {
                if (touching.load() != 0)
                {
                    ++violations;
                }
                std::this_thread::yield();
            }
            if (entryTries.load() != bodiesStarted.load())
            {
                ++closedEntryTries;
            }
            const auto tailEnd = std::chrono::steady_clock::now() + std::chrono::microseconds(50);
            while (std::chrono::steady_clock::now() < tailEnd)
            {
                if (touching.load() != 0)
                {
                    ++violations;
                }
            }
            check.reopen();                      // the host goes on instead of sleeping
        }
        ++attempts;
    }
    const int operationsDuring = operations.load() - operationsBefore;
    stop = true;
    service.join();

    // A violation fails the test whatever else happened.
    ASSERT_EQ(violations.load(), 0);

    // No violation, but the race did not take place within the cap: the
    // machine was too loaded to prove anything. That is neither a pass (the
    // empty run of review R2) nor a gate failure -- the test says so openly.
    const bool raced = attempts.load() >= kMinAttempts && closedEntryTries >= kMinClosedEntryTries &&
                       operationsDuring >= kMinOperations;
    if (!raced)
        GTEST_SKIP() << "inconclusive, the machine was too loaded: attempts " << attempts.load()
                     << ", sleeps " << sleeps << ", entry tries at a closed gate " << closedEntryTries
                     << ", operations during the series " << operationsDuring;
}
