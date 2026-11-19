// Concurrency stress for FaultRecorder (decision H6, A2; A2b). Several threads
// call record() (rows + CRC inside the critical section) while a "loop" thread
// writes and erases the breadcrumb, and a "sending side" freezes reports and
// acknowledges them. We prove: no deadlock or assert under contention; the
// record's CRC stays consistent; and no fault is lost or counted twice -- every
// fault ends up in exactly one acknowledged row, a row still in the table, or
// the overflow count. That would fail if the critical section did not
// serialize, or if a fault recorded between a freeze and its ack could vanish
// (Ch3 11.3, scenario 3).
#include "core/loop/Breadcrumb.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/FaultRecorder.h"
#include "core/loop/ports/FaultEventPort.h"
#include "loop/FakeRandomSource.h"
#include "loop/FakeRecordLifeCounter.h"
#include "loop/HostWakeSignal.h"
#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

// A real mutual-exclusion critical section (the counting FakeCriticalSection
// gives no real exclusion). On the board portENTER_CRITICAL is a real lock, so
// this matches the hardware semantics the code relies on.
class MutexCriticalSection : public ICriticalSection {
public:
    void enter() override
    {
        m_.lock();
    }
    void exit() override
    {
        m_.unlock();
    }

private:
    std::mutex m_;
};

}  // namespace

TEST(FaultRecorderStress, ConcurrentRecordsFreezesAndAcksLoseNothing)
{
    constexpr int kThreads = 4;
    constexpr int kPerThread = 10000;
    constexpr uint64_t kTotal = uint64_t{kThreads} * kPerThread;

    FaultRecordData       rec;
    Breadcrumb            crumb;
    MutexCriticalSection  cs;
    HostWakeSignal        wake;
    FaultEventPort        port{wake};
    FakeRecordLifeCounter lives;
    FakeRandomSource      random;
    FaultRecorder         fr{rec, crumb, cs, port, lives, random};
    fr.initialize(StartFacts{});

    std::atomic<bool> stop{false};
    uint64_t acknowledged = 0;   // Faults in rows the "server" acknowledged.
    uint64_t overflowAcked = 0;  // Overflow counts the "server" acknowledged.

    // The loop thread and the sending side: breadcrumb, flag, report, ack.
    std::thread loop([&] {
        int pass = 0;
        while (!stop.load(std::memory_order_acquire))
        {
            fr.beginHandling(EventType::Timer, State::Guard, Movement::Moving, PowerMode::Normal);
            fr.endHandling();
            port.take();   // racing the recorders' sets; harmless (the fact lives in the rows)
            if (++pass % 8 == 0)
            {
                const FaultReportSnapshot s = fr.freezeForReport();
                std::vector<uint32_t> ids;
                for (uint8_t i = 0; i < s.rowCount; ++i)
                {
                    ids.push_back(s.rows[i].faultId);
                    acknowledged += s.rows[i].count;
                }
                if (s.accumulatorsId != 0)
                {
                    ids.push_back(s.accumulatorsId);
                    overflowAcked += s.accumulators.overflowCount;
                }
                fr.markReported(s.recordId, ids);
            }
        }
    });

    // Few distinct details, so rows fill and overflow happens too.
    std::vector<std::thread> recorders;
    for (int t = 0; t < kThreads; ++t)
    {
        recorders.emplace_back([&, t] {
            for (int i = 0; i < kPerThread; ++i)
            {
                fr.record(FaultKind::OperationTimeout, static_cast<uint16_t>((t * 7 + i) % 20));
            }
        });
    }
    for (auto& th : recorders)
    {
        th.join();
    }
    stop.store(true, std::memory_order_release);
    loop.join();

    // The record survived concurrency intact: it is still the same life.
    EXPECT_EQ(rec.magic, FaultRecorder::kRecordMagic);
    EXPECT_EQ(rec.recordId, 1u) << "a corrupt CRC would have started an unknown life";

    // Every fault is in exactly one place. Counts never saturate here: a row
    // holds at most kTotal = 40000 < 65535.
    uint64_t remaining = 0;
    for (const FaultRow& row : rec.rows)
    {
        if (row.state != FaultRowState::Free)
        {
            remaining += row.count;
        }
    }
    remaining += rec.live.overflowCount + rec.frozen.overflowCount;
    EXPECT_EQ(acknowledged + overflowAcked + remaining, kTotal);

    // The breadcrumb's own struct is intact (single writer).
    EXPECT_EQ(crumb.magic, FaultRecorder::kCrumbMagic);

    // The flag still works after the storm. Only a new row rings, so the last
    // report is sent and acknowledged first: a table left full of rows not yet
    // acknowledged would put the fault into the overflow, which rings no more.
    const FaultReportSnapshot last = fr.freezeForReport();
    std::vector<uint32_t> lastIds;
    for (uint8_t i = 0; i < last.rowCount; ++i)
    {
        lastIds.push_back(last.rows[i].faultId);
    }
    if (last.accumulatorsId != 0)
    {
        lastIds.push_back(last.accumulatorsId);
    }
    fr.markReported(last.recordId, lastIds);
    port.take();
    fr.record(FaultKind::SourceLimit, 0);
    EXPECT_TRUE(port.nonEmpty());
}
