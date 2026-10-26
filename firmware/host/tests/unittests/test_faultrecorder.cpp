#include "core/loop/FaultRecorder.h"
#include "LoopFakes.h"
#include <gtest/gtest.h>

using namespace ubisum;

namespace {
struct Fix {
    FaultRecordData rec;
    Breadcrumb crumb;
    FakeCriticalSection cs;
    FakeLoopClock clock;
    FakeWakeSignal wake;
    FaultRecorder fr{rec, crumb, cs, clock, wake};
};
}  // namespace

TEST(FaultRecorder, RecordFirstAndSubsequent) {
    Fix f;
    f.clock.now = 42;
    f.fr.record(FaultKind::StaleTimerEntry, 700);   // 16-bit detail (I8)

    EXPECT_EQ(f.rec.counts[static_cast<size_t>(FaultKind::StaleTimerEntry)], 1);
    EXPECT_EQ(f.rec.firstKind, FaultKind::StaleTimerEntry);
    EXPECT_EQ(f.rec.firstDetail, 700);
    EXPECT_EQ(f.wake.ringCount, 1);   // the loop is rung after the section (I1)
    EXPECT_TRUE(f.rec.hasUnreported);
    EXPECT_TRUE(f.fr.isPending());
    EXPECT_EQ(f.cs.maxDepth, 1);   // the field+CRC write was in a critical section
    EXPECT_EQ(f.cs.depth, 0);      // balanced

    f.fr.record(FaultKind::SourceLimit, 3);
    EXPECT_EQ(f.rec.counts[static_cast<size_t>(FaultKind::SourceLimit)], 1);
    EXPECT_EQ(f.rec.firstKind, FaultKind::StaleTimerEntry);  // first stays first

    f.fr.clearPending();
    EXPECT_FALSE(f.fr.isPending());
}

TEST(FaultRecorder, TakeReportInLifeVsReset) {
    {
        Fix f;
        f.fr.record(FaultKind::OperationTimeout, 2);
        auto r = f.fr.takeReport(StartKind::DeepSleepWake, ResetReason::DeepSleepWake);
        EXPECT_TRUE(r.hasReport);
        EXPECT_EQ(r.firstKind, FaultKind::OperationTimeout);
        EXPECT_EQ(r.counts[static_cast<size_t>(FaultKind::OperationTimeout)], 1);
        EXPECT_FALSE(r.dueNow);     // same life: machine schedules it in 1 h
    }
    {
        Fix f;
        f.fr.record(FaultKind::OperationTimeout, 2);
        auto r = f.fr.takeReport(StartKind::ColdOrReset, ResetReason::PowerOn);
        EXPECT_TRUE(r.hasReport);
        EXPECT_TRUE(r.dueNow);      // reset path: send now
    }
}

// A record with a valid magic but a stale CRC (garbage after a power loss, or a
// cross-core panic mid-write) must be reset by record(), not incremented and
// re-CRC'd into a clean-looking report (review-2 K8).
TEST(FaultRecorder, GarbageWithGoodMagicBadCrcIsNotLaundered) {
    Fix f;
    f.rec.magic = FaultRecorder::kRecordMagic;                               // looks ours
    f.rec.counts[static_cast<size_t>(FaultKind::StaleTimerEntry)] = 60000;     // impossible
    f.rec.firstDetail = 200;
    f.rec.hasUnreported = true;
    f.rec.crc = 0;                                                           // does not match

    f.fr.record(FaultKind::WatchdogReset, 9);   // the start-of-life CrashGuard write

    EXPECT_EQ(f.rec.counts[static_cast<size_t>(FaultKind::StaleTimerEntry)], 0);
    EXPECT_EQ(f.rec.counts[static_cast<size_t>(FaultKind::WatchdogReset)], 1);
    EXPECT_EQ(f.rec.firstKind, FaultKind::WatchdogReset);
    EXPECT_EQ(f.rec.firstDetail, 9);

    auto r = f.fr.takeReport(StartKind::ColdOrReset, ResetReason::Watchdog);
    EXPECT_TRUE(r.hasReport);
    EXPECT_EQ(r.counts[static_cast<size_t>(FaultKind::StaleTimerEntry)], 0);
    EXPECT_EQ(r.counts[static_cast<size_t>(FaultKind::WatchdogReset)], 1);
}

// After the report is sent the counters zero, hasUnreported clears, and
// lastReportUs is stamped (spec 12.6; review-2 K9).
TEST(FaultRecorder, MarkReportedClearsUnreportedAndStampsTime) {
    Fix f;
    f.fr.record(FaultKind::OperationTimeout, 2);
    f.fr.record(FaultKind::SourceLimit, 1);
    EXPECT_TRUE(f.rec.hasUnreported);

    f.fr.markReported(123456);
    EXPECT_FALSE(f.rec.hasUnreported);
    EXPECT_EQ(f.rec.lastReportUs, 123456u);
    for (size_t i = 0; i < kFaultKindCount; ++i) EXPECT_EQ(f.rec.counts[i], 0) << "count " << i;

    auto r = f.fr.takeReport(StartKind::DeepSleepWake, ResetReason::DeepSleepWake);
    EXPECT_FALSE(r.hasReport);   // the record is still valid, just nothing outstanding
}

TEST(FaultRecorder, BreadcrumbOnlyForWatchdogOrPanic) {
    {
        Fix f;
        f.fr.beginHandling(static_cast<EventType>(5), static_cast<State>(1),
                           static_cast<Movement>(2), static_cast<PowerMode>(0));
        auto r = f.fr.takeReport(StartKind::ColdOrReset, ResetReason::Watchdog);
        EXPECT_TRUE(r.hasBreadcrumb);
        EXPECT_EQ(r.crumbEventType, 5);
        EXPECT_EQ(r.crumbState, 1);
        EXPECT_EQ(r.crumbMovement, 2);
        EXPECT_FALSE(f.crumb.active);   // cleared after reading
    }
    {
        Fix f;
        f.fr.beginHandling(static_cast<EventType>(5), static_cast<State>(1),
                           static_cast<Movement>(2), static_cast<PowerMode>(0));
        auto r = f.fr.takeReport(StartKind::DeepSleepWake, ResetReason::DeepSleepWake);
        EXPECT_FALSE(r.hasBreadcrumb);  // not a hang path
    }
    {
        Fix f;
        f.fr.beginHandling(static_cast<EventType>(5), static_cast<State>(1),
                           static_cast<Movement>(2), static_cast<PowerMode>(0));
        f.fr.endHandling();             // finished cleanly
        auto r = f.fr.takeReport(StartKind::ColdOrReset, ResetReason::Watchdog);
        EXPECT_FALSE(r.hasBreadcrumb);  // not active
    }
}

// The magic is the format version (I7): a record written in another format reads
// as empty -- "same size, other meaning" must not be trusted.
TEST(FaultRecorder, ForeignFormatMagicReadsAsEmpty) {
    Fix f;
    f.fr.record(FaultKind::OperationTimeout, 2);
    f.rec.magic = 0x55B1C0DEu;                       // the previous format's magic
    auto r = f.fr.takeReport(StartKind::ColdOrReset, ResetReason::PowerOn);
    EXPECT_FALSE(r.hasReport);
}

// Review-3: the report says WHICH operations timed out, not only the first --
// a board whose motion bus hangs every day shows as MotionRead x N.
TEST(FaultRecorder, TimeoutsAreCountedPerOperationKind)
{
    Fix f;
    f.fr.record(FaultKind::OperationTimeout, static_cast<uint16_t>(OperationKind::CellScan));
    for (int i = 0; i < 6; ++i)
    {
        f.fr.record(FaultKind::OperationTimeout, static_cast<uint16_t>(OperationKind::MotionRead));
    }
    auto r = f.fr.takeReport(StartKind::DeepSleepWake, ResetReason::DeepSleepWake);
    EXPECT_EQ(r.firstDetail, static_cast<uint16_t>(OperationKind::CellScan));   // first stays first
    EXPECT_EQ(r.timeoutCounts[static_cast<size_t>(OperationKind::CellScan)], 1);
    EXPECT_EQ(r.timeoutCounts[static_cast<size_t>(OperationKind::MotionRead)], 6);
    EXPECT_EQ(r.counts[static_cast<size_t>(FaultKind::OperationTimeout)], 7);
}

// The health counters: no doorbell (nothing broke), the maximum lateness in
// milliseconds, saturated; zeroed with the report.
TEST(FaultRecorder, HealthCountersTravelWithTheReportAndAreZeroedAfter)
{
    Fix f;
    f.fr.noteGuardLateness(1'500'000);
    f.fr.noteGuardLateness(400'000);
    f.fr.noteGuardLateness(400'000'000);          // 400 s: saturates at 65 535 ms
    f.fr.noteRipenedUnnotified();
    f.fr.noteRipenedUnnotified();
    EXPECT_EQ(f.wake.ringCount, 0);
    EXPECT_FALSE(f.fr.isPending());
    auto r = f.fr.takeReport(StartKind::DeepSleepWake, ResetReason::DeepSleepWake);
    EXPECT_EQ(r.maxGuardLateMs, 0xFFFF);
    EXPECT_EQ(r.ripenedUnnotified, 2);
    f.fr.markReported(100);
    EXPECT_EQ(f.rec.maxGuardLateMs, 0);
    EXPECT_EQ(f.rec.ripenedUnnotified, 0);
    EXPECT_EQ(f.rec.timeoutCounts[0], 0);
}
