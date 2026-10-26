// Concurrency stress for FaultRecorder (decision H6, A2). Several threads call
// record() (which writes the RTC struct + CRC inside the critical section) while
// a "loop" thread writes and erases the breadcrumb and polls the pending flag.
// We prove: no deadlock/assert under contention; the record CRC stays consistent
// (takeReport still validates it); and every increment lands (sum of counts ==
// total records) -- which would fail if the critical section didn't serialize.
#include "core/loop/FaultRecorder.h"
#include "LoopFakes.h"
#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

using namespace ubisum;

namespace {

// A real mutual-exclusion critical section (the counting FakeCriticalSection
// gives no real exclusion). On the board portENTER_CRITICAL is a real lock, so
// this matches the hardware semantics the code relies on.
class MutexCriticalSection : public ICriticalSection {
public:
    void enter() override { m_.lock(); }
    void exit() override { m_.unlock(); }
private:
    std::mutex m_;
};

}  // namespace

TEST(FaultRecorderStress, ConcurrentRecordsAreSerialized) {
    constexpr int kThreads = 4;
    constexpr int kPerThread = 10000;
    constexpr int kTotal = kThreads * kPerThread;   // 40000 < 65535: counts never saturate

    FaultRecordData      rec;
    Breadcrumb           crumb;
    MutexCriticalSection cs;
    FakeLoopClock            clock;
    HostWakeSignal       wake;
    FaultRecorder        fr{rec, crumb, cs, clock, wake};

    std::atomic<bool> stop{false};

    // The "loop" thread: write-ahead + erase the breadcrumb, poll the flag.
    std::thread loop([&] {
        while (!stop.load(std::memory_order_acquire)) {
            fr.beginHandling(EventType::Timer, State::Guard, Movement::Moving, PowerMode::Normal);
            fr.endHandling();
            if (fr.isPending()) {
                fr.clearPending();   // racing the recorders' sets; harmless (fact lives in rec_)
            }
        }
    });

    // Several recorder threads hammering record() with assorted kinds.
    std::vector<std::thread> recorders;
    for (int t = 0; t < kThreads; ++t) {
        recorders.emplace_back([&, t] {
            const FaultKind kind = static_cast<FaultKind>(t % kFaultKindCount);
            for (int i = 0; i < kPerThread; ++i) {
                fr.record(kind, static_cast<uint16_t>(i));
            }
        });
    }
    for (auto& th : recorders) th.join();
    stop.store(true, std::memory_order_release);
    loop.join();

    // No lost increments: the critical section serialized every record().
    uint64_t sum = 0;
    for (size_t i = 0; i < kFaultKindCount; ++i) sum += rec.counts[i];
    EXPECT_EQ(sum, static_cast<uint64_t>(kTotal));

    // The record struct survived concurrency intact: magic + CRC validate, so
    // takeReport produces a report rather than discarding it as garbage.
    EXPECT_EQ(rec.magic, FaultRecorder::kRecordMagic);
    auto report = fr.takeReport(StartKind::DeepSleepWake, ResetReason::DeepSleepWake);
    EXPECT_TRUE(report.hasReport);

    // The breadcrumb's own struct is intact (single-writer).
    EXPECT_EQ(crumb.magic, FaultRecorder::kCrumbMagic);

    // The flag mechanism still works after the storm.
    fr.clearPending();
    fr.record(FaultKind::SourceLimit, 0);
    EXPECT_TRUE(fr.isPending());
}
