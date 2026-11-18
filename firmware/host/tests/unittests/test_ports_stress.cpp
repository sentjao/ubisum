// Two threads on one port (event loop spec 9.2, 15; decisions G3, I1, J15).
// A source thread posts thousands of "started/stopped" while a loop thread takes
// and waits on the doorbell. Proves: no deadlock or data race, the last state
// reaches the loop, and an event posted during the walk is never slept through.
// Runs under ThreadSanitizer in the sanitizer build.
#include "core/loop/EventPorts.h"
#include "core/loop/ports/FaultEventPort.h"
#include "core/loop/ports/MotionPort.h"
#include "loop/FakeFaultSink.h"
#include "loop/FakePortLock.h"
#include "loop/HostWakeSignal.h"
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

TEST(PortStress, LastStateArrivesAndOrderHolds) {
    FakePortLock   lock;
    HostWakeSignal wake;
    FakeFaultSink  faults;
    MotionPort     motion{lock, wake, faults};
    PortSet ports;
    ports.add(motion);

    constexpr int kPosts = 20000;
    std::atomic<bool> done{false};
    std::thread source([&] {
        for (int i = 0; i < kPosts; ++i) {
            if (i % 2 == 0)
            {
                motion.motionStarted();
            }
            else
            {
                motion.motionStopped();
            }
        }
        done = true;
        wake.ring();
    });

    EventType last = EventType::MotionStopped;
    int taken = 0;
    for (;;) {
        while (auto e = ports.takeNext()) {
            last = e->type();
            ++taken;
        }
        if (done && !ports.anyNonEmpty()) break;
        wake.waitUntil(std::nullopt);
    }
    source.join();
    while (auto e = ports.takeNext()) { last = e->type(); ++taken; }

    EXPECT_GT(taken, 0);
    EXPECT_EQ(last, EventType::MotionStopped);   // kPosts is even: the last post was "stopped"
    EXPECT_EQ(faults.records.size(), 0u);        // a state port never records SourceLimit
}

// Fault flags from several tasks against the loop taking them: after the last
// fault, the loop still finds the flag -- no fault is slept through.
TEST(PortStress, FaultFlagIsNeverLostAfterTheLastFault) {
    HostWakeSignal wake;
    FaultEventPort port{wake};
    PortSet ports;
    ports.add(port);

    constexpr int kThreads = 4;
    constexpr int kFaults = 5000;
    std::atomic<int> left{kThreads};
    std::vector<std::thread> sources;
    for (int t = 0; t < kThreads; ++t)
    {
        sources.emplace_back([&] {
            for (int i = 0; i < kFaults; ++i)
            {
                port.faultRecorded();
            }
            left.fetch_sub(1);
            wake.ring();   // after the count: the loop's last check sees it
        });
    }
    // A flag set once is taken once: more takes than sets mean a flag that
    // never clears, and the drain stops there instead of spinning.
    constexpr int kSets = kThreads * kFaults;
    int taken = 0;
    for (;;)
    {
        while (taken <= kSets && ports.takeNext())
        {
            ++taken;
        }
        if (taken > kSets || left.load() == 0)
            break;
        wake.waitUntil(std::nullopt);
    }
    for (auto& th : sources)
    {
        th.join();
    }
    // Every source finished after its last set; a set after the loop's last
    // take is still in the flag.
    while (taken <= kSets && ports.takeNext())
    {
        ++taken;
    }
    EXPECT_GT(taken, 0);
    EXPECT_LE(taken, kSets) << "the flag does not clear at take";
    EXPECT_FALSE(port.nonEmpty());
}
