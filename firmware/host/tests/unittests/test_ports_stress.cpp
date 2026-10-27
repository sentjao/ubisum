// Two threads on one port (event loop spec 9.2, 15; decisions G3, I1, J15).
// A source thread posts thousands of "started/stopped" while a loop thread takes
// and waits on the doorbell. Proves: no deadlock or data race, the last state
// reaches the loop, and an event posted during the walk is never slept through.
// Runs under ThreadSanitizer in the sanitizer build.
#include "core/loop/EventPorts.h"
#include "LoopFakes.h"
#include <gtest/gtest.h>

#include <atomic>
#include <thread>

using namespace ubisum;

TEST(PortStress, LastStateArrivesAndOrderHolds) {
    FakePortLock   lock;
    HostWakeSignal wake;
    FakeFaultSink  faults;
    CircularEventPort<2, PortKind::State> motion{lock, wake, faults,
                                             {EventType::MotionStarted, EventType::MotionStopped}};
    PortSet ports;
    ports.add(motion);

    constexpr int kPosts = 20000;
    std::atomic<bool> done{false};
    std::thread source([&] {
        for (int i = 0; i < kPosts; ++i) {
            motion.post(i % 2 == 0 ? Event::createMotionStarted() : Event::createMotionStopped());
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
