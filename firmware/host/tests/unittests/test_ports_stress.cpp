// Two threads on one port (event loop spec 9.2, 15; decisions G3, I1, J15).
// A source thread posts thousands of "started/stopped" while a loop thread takes
// and waits on the doorbell. Proves: no deadlock or data race, the last state
// reaches the loop, and an event posted during the walk is never slept through.
// Runs under ThreadSanitizer in the sanitizer build.
#include "core/loop/EventPorts.h"
#include "core/loop/SourcePorts.h"
#include "LoopFakes.h"
#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

using namespace ubisum;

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

// The command processor and the loop on two threads: the processor puts the
// next command only after the receipt; no command is ever replaced.
TEST(PortStress, CommandReceiptKeepsOneCommandInWork) {
    FakePortLock   lock;
    HostWakeSignal wake;
    FakeFaultSink  faults;
    CommandPort    commands{lock, wake, faults};
    PortSet ports;
    ports.add(commands);

    constexpr CmdSeq kCommands = 2000;
    std::atomic<bool> done{false};
    std::atomic<bool> receiptLate{false};
    std::thread processor([&] {
        for (CmdSeq seq = 1; seq <= kCommands; ++seq)
        {
            // A receipt that never comes must fail the test, not hang it.
            const auto giveUpAt = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (!commands.lastCommandHandled())
            {
                if (std::chrono::steady_clock::now() > giveUpAt)
                {
                    receiptLate = true;
                    break;
                }
                std::this_thread::yield();
            }
            if (receiptLate)
                break;
            commands.cmdSetConfig(seq);
        }
        done = true;
        wake.ring();
    });

    CmdSeq expected = 1;
    for (;;)
    {
        while (const std::optional<Event> e = ports.takeNext())
        {
            EXPECT_EQ(e->cmdSeq(), expected);
            ++expected;
            ports.delivered(*e);
        }
        if (done && !ports.anyNonEmpty())
            break;
        wake.waitUntil(std::nullopt);
    }
    processor.join();
    EXPECT_FALSE(receiptLate.load()) << "the receipt never came";
    EXPECT_EQ(expected, kCommands + 1);
    EXPECT_TRUE(faults.records.empty()) << "a command was replaced";
}
