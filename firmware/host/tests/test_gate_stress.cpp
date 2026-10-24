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
#include "LoopFakes.h"
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <set>
#include <thread>

using namespace ubisum;

namespace {

struct ThreadedRig {
    FakeFaultSink      faults;
    HostLock           regLock;
    ActivityRegistry   reg{faults, faults, regLock};
    HostGateSync       sync;
    ThreadTaskIdentity tasks;          // the test thread is the loop task
    SleepGate          gate{sync, tasks};
    HostWakeSignal     wake;
    FakeClock          clock;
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
    void onStart() override {}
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
    src.start();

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
    src.start();

    std::atomic<int>  touching{0};
    std::atomic<bool> stop{false};
    std::atomic<int>  violations{0};
    std::atomic<int>  attempts{0};               // finished last checks of the loop
    std::thread service([&] {
        int ops = 0;
        while (!stop) {
            src.run(OperationKind::MotionRead, 1'000'000, [&](OpToken) {
                ++touching;                      // the fact moves only in here
                std::this_thread::yield();
                --touching;
            });
            // A free window the scheduler cannot take away: every tenth
            // operation the service waits OUTSIDE any operation until the loop
            // has finished two more checks, so at least one whole check falls
            // into the pause and says "sleep". The other operations still race
            // the loop. Without this the test passed or failed by load alone.
            if (++ops % 10 == 0)
            {
                const int target = attempts.load() + 2;
                while (!stop && attempts.load() < target)
                {
                    std::this_thread::yield();
                }
            }
        }
    });

    // The loop runs by result, not by a fixed number of attempts: under load
    // the service thread can be preempted inside an operation for longer than
    // thousands of attempts take, and a fixed count then ended with no "sleep"
    // at all. The time cap only stops a broken gate from hanging the run.
    constexpr int  kMinAttempts = 3000;
    constexpr int  kMinSleeps   = 20;
    const auto     giveUpAt = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    int sleeps = 0;
    const SleepPlan plan = SleepPlan::regular(std::nullopt, false, 0);
    for (int i = 0; i < kMinAttempts || sleeps < kMinSleeps; ++i) {
        if (std::chrono::steady_clock::now() > giveUpAt)
            break;
        if (check.closeAndCheck(plan)) {         // "going to sleep"
            ++sleeps;
            for (int k = 0; k < 50; ++k) {       // the window until esp_deep_sleep_start()
                if (touching.load() != 0) ++violations;
                std::this_thread::yield();
            }
            check.reopen();                      // the host goes on instead of sleeping
        }
        ++attempts;
    }
    stop = true;
    service.join();

    EXPECT_EQ(violations.load(), 0);
    EXPECT_GE(sleeps, kMinSleeps);               // the check did say "sleep", many times
}
