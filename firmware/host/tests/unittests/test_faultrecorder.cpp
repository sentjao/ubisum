// FaultRecorder: summary rows with ids, the record's life, freeze and ack
// (spec change Ch3 11 and 14; spec change log 4.11-4.13; A2b).
#include "core/Event.h"
#include "core/loop/Breadcrumb.h"
#include "core/loop/Crc32.h"
#include "core/loop/FaultKind.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/FaultRecorder.h"
#include "core/loop/OperationKind.h"
#include "core/loop/StartFacts.h"
#include "core/loop/ports/FaultEventPort.h"
#include "loop/FakeCriticalSection.h"
#include "loop/FakeRandomSource.h"
#include "loop/FakeRecordLifeCounter.h"
#include "loop/FakeWakeSignal.h"
#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

// The RTC memory and what the recorder needs, without the recorder itself, so
// a test can build a second recorder over the same memory: that is what a
// reset or a deep-sleep wake looks like to the code.
struct Board {
    FaultRecordData       rec;
    Breadcrumb            crumb;
    FakeCriticalSection   cs;
    FakeWakeSignal        wake;
    FaultEventPort        port{wake};
    FakeRecordLifeCounter lives;
    FakeRandomSource      random;

    Board()
    {
        lives.next = 7;
        lives.insideSection = [this] { return cs.depth > 0; };
    }
};

// The image the tests run as, and another one: a cable flash of another build
// or a rollback.
constexpr ImageFingerprint kImage{0xA1, 0xB2, 0xC3, 0xD4, 0x01, 0x02, 0x03, 0x04};
constexpr ImageFingerprint kOtherImage{0x11, 0x22, 0x33, 0x44, 0x01, 0x02, 0x03, 0x04};

StartFacts startAfter(ResetReason reason, ImageFingerprint image = kImage)
{
    StartFacts facts;
    facts.resetReason = reason;
    facts.image = image;
    return facts;
}

struct Fix {
    Board b;
    std::unique_ptr<FaultRecorder> recorder;
    FaultRecordData& rec = b.rec;

    Fix()
    {
        boot();
    }

    // A start of app_main: a new recorder over the same RTC memory.
    void boot(ResetReason reason = ResetReason::DeepSleepWake, ImageFingerprint image = kImage)
    {
        recorder = std::make_unique<FaultRecorder>(b.rec, b.crumb, b.cs, b.port, b.lives, b.random);
        recorder->initialize(startAfter(reason, image));
    }

    FaultRecorder& fr()
    {
        return *recorder;
    }
};

// A direct change of the RTC memory in a test, made valid again: the CRC the
// recorder checks is computed the same way.
void reseal(FaultRecordData& rec)
{
    rec.crc = crc32(&rec, offsetof(FaultRecordData, crc));
}

// A power loss: RTC memory gone. A named empty record, not a temporary:
// assigning a value-initialized temporary of FaultRecordData trips an internal
// compiler error in GCC 13 under -fsanitize=thread.
void losePower(FaultRecordData& rec)
{
    const FaultRecordData empty;
    rec = empty;
}

uint16_t op(OperationKind k)
{
    return static_cast<uint16_t>(k);
}

// Every id a report carries: its rows and, if any, its accumulators -- what
// the server acknowledges after storing the report.
std::vector<uint32_t> idsOf(const FaultReportSnapshot& s)
{
    std::vector<uint32_t> ids;
    for (uint8_t i = 0; i < s.rowCount; ++i)
    {
        ids.push_back(s.rows[i].faultId);
    }
    if (s.accumulatorsId != 0)
    {
        ids.push_back(s.accumulatorsId);
    }
    if (s.degradedMaskId != 0)
    {
        ids.push_back(s.degradedMaskId);
    }
    return ids;
}

const FaultRow* rowOf(const FaultReportSnapshot& s, FaultKind kind, uint16_t detail)
{
    for (uint8_t i = 0; i < s.rowCount; ++i)
    {
        if (s.rows[i].kind == kind && s.rows[i].detail == detail)
            return &s.rows[i];
    }
    return nullptr;
}

int rowsIn(const FaultRecordData& rec, FaultRowState state)
{
    int n = 0;
    for (const FaultRow& row : rec.rows)
    {
        if (row.state == state)
        {
            ++n;
        }
    }
    return n;
}

// Fills every row with a distinct ordinary fault.
void fillTable(FaultRecorder& fr)
{
    for (uint16_t d = 0; d < kFaultRowCount; ++d)
    {
        fr.record(FaultKind::StaleTimerEntry, d);
    }
}

}  // namespace

// --- the record's life (spec change log 4.11-4.13) ---------------------------

TEST(FaultRecorder, EmptyRecordStartsALifeFromTheCounterOutsideTheSection)
{
    Fix f;
    EXPECT_EQ(f.b.lives.calls, 1);
    EXPECT_FALSE(f.b.lives.calledInsideSection) << "the board's counter writes flash";
    EXPECT_EQ(f.rec.recordId, 7u);
    EXPECT_EQ(f.rec.magic, FaultRecorder::kRecordMagic);
    EXPECT_FALSE(f.fr().hasOutstandingRows());
}

TEST(FaultRecorder, ValidRecordKeepsItsLifeWithoutTouchingTheCounter)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    f.boot();   // a reset or a deep-sleep wake: RTC kept
    EXPECT_EQ(f.b.lives.calls, 1);
    EXPECT_EQ(f.rec.recordId, 7u);
    EXPECT_TRUE(f.fr().hasOutstandingRows());
}

TEST(FaultRecorder, RecordLifeRenewedAfterPowerLoss)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    losePower(f.rec);
    f.boot();
    EXPECT_EQ(f.b.lives.calls, 2);
    EXPECT_EQ(f.rec.recordId, 8u);
    EXPECT_FALSE(f.fr().hasOutstandingRows());
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    EXPECT_EQ(f.rec.rows[0].faultId, 1u) << "ids start over -- recordId tells the lives apart";
}

TEST(FaultRecorder, BrokenLifeCounterGivesAnUnknownLifeAndStillRecords)
{
    Board b;
    b.lives.broken = true;
    FaultRecorder fr{b.rec, b.crumb, b.cs, b.port, b.lives, b.random};
    fr.initialize(startAfter(ResetReason::PowerOn));
    EXPECT_TRUE(isUnknownLife(b.rec.recordId)) << std::hex << b.rec.recordId;
    fr.record(FaultKind::SafeMode, 0);
    EXPECT_TRUE(fr.hasOutstandingRows());
}

// The magic is the format version (I7): a record written in another format is
// not this one, whatever it holds.
TEST(FaultRecorder, ForeignFormatMagicStartsANewLife)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, 2);
    f.rec.magic = 0x55B1C0E7u;   // an older format's magic
    reseal(f.rec);
    f.boot();
    EXPECT_EQ(f.rec.recordId, 8u);
    EXPECT_FALSE(f.fr().hasOutstandingRows());
}

// The format just before this one: its reserved bytes still held a health
// counter. A record left by that firmware, CRC intact, must not be read with
// the new meaning: it starts a new life and the reserved bytes are clean.
TEST(FaultRecorder, PreviousFormatRecordStartsANewLife)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, 2);
    f.rec.magic = 0x55B1C0F3u;
    f.rec.live.reserved[0] = 42;   // the old counter's byte
    reseal(f.rec);
    f.boot();
    EXPECT_EQ(f.rec.recordId, 8u);
    EXPECT_EQ(f.rec.magic, FaultRecorder::kRecordMagic);
    EXPECT_FALSE(f.fr().hasOutstandingRows());
    for (const uint8_t byte : f.rec.live.reserved)
    {
        EXPECT_EQ(byte, 0);
    }
}

// The format before the removed operation kind: the same bytes, but its
// details count the kinds differently. Read with the new numbering, a row
// would name the wrong operation, so the record starts a new life.
TEST(FaultRecorder, RecordBeforeTheOperationRenumberingStartsANewLife)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, static_cast<uint16_t>(OperationKind::ModemRecovery));
    f.rec.magic = 0x55B1C0F4u;
    reseal(f.rec);
    f.boot();
    EXPECT_EQ(f.rec.recordId, 8u);
    EXPECT_EQ(f.rec.magic, FaultRecorder::kRecordMagic);
    EXPECT_FALSE(f.fr().hasOutstandingRows());
}

// A record with a valid magic but a stale CRC, found after initialize() (open
// question 4): it is not incremented and re-CRC'd into a clean-looking report
// (review-2 K8), and its new life is an unknown one.
TEST(FaultRecorder, CorruptRecordInLifeIsNotLaunderedAndRestartsAsUnknownLife)
{
    Fix f;
    f.fr().record(FaultKind::StaleTimerEntry, 700);
    f.rec.rows[0].count = 60000;   // garbage, CRC not updated
    f.fr().record(FaultKind::WatchdogReset, 9);

    EXPECT_TRUE(isUnknownLife(f.rec.recordId)) << std::hex << f.rec.recordId;
    EXPECT_EQ(f.rec.rows[0].kind, FaultKind::WatchdogReset);
    EXPECT_EQ(f.rec.rows[0].count, 1);
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Live), 1);
    EXPECT_EQ(f.b.lives.calls, 1) << "never the flash counter inside the section";
}

// --- rows -------------------------------------------------------------------

TEST(FaultRecorder, RecordRingsTheLoopAfterTheSection)
{
    Fix f;
    f.fr().record(FaultKind::StaleTimerEntry, 700);   // 16-bit detail (I8)
    EXPECT_EQ(f.b.wake.ringCount, 1);
    EXPECT_TRUE(f.b.port.nonEmpty());
    EXPECT_EQ(f.b.cs.depth, 0);   // balanced
    ASSERT_TRUE(f.b.port.take().has_value());
    EXPECT_FALSE(f.b.port.nonEmpty());
}

// --- a fault lost in sleep ---------------------------------------------------

// The deep-sleep wake: an urgent fault no report has carried yet is told to
// the fault port again -- its flag was lost with RAM.
TEST(FaultRecorder, AnnounceTellsAnUrgentFaultNoReportCarried)
{
    Fix f;
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    f.b.port.take();                 // the flag died with RAM
    const int rings = f.b.wake.ringCount;
    f.boot();                        // a deep-sleep wake: the record is kept
    f.fr().announceUrgentFaultLostInSleep();
    EXPECT_TRUE(f.b.port.nonEmpty());
    EXPECT_EQ(f.b.wake.ringCount, rings + 1);
}

TEST(FaultRecorder, AnnounceLeavesAnOrdinaryFaultForTheNextSession)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    f.b.port.take();
    f.boot();
    f.fr().announceUrgentFaultLostInSleep();
    EXPECT_FALSE(f.b.port.nonEmpty());
}

// A report already carries it: nothing new to tell, even before its ack.
TEST(FaultRecorder, AnnounceIsSilentForAnUrgentFaultAlreadyInAReport)
{
    Fix f;
    f.fr().record(FaultKind::SafeMode, 0);
    f.b.port.take();
    f.fr().freezeForReport();
    f.boot();
    f.fr().announceUrgentFaultLostInSleep();
    EXPECT_FALSE(f.b.port.nonEmpty());
}

TEST(FaultRecorder, SameKindAndDetailCountInOneRow)
{
    Fix f;
    for (int i = 0; i < 6; ++i)
    {
        f.fr().record(FaultKind::OperationTimeout, op(OperationKind::MotionRead));
    }
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::CellScan));
    const auto s = f.fr().freezeForReport();
    ASSERT_EQ(s.rowCount, 2);
    const FaultRow* motion = rowOf(s, FaultKind::OperationTimeout, op(OperationKind::MotionRead));
    const FaultRow* cell = rowOf(s, FaultKind::OperationTimeout, op(OperationKind::CellScan));
    ASSERT_NE(motion, nullptr);
    ASSERT_NE(cell, nullptr);
    EXPECT_EQ(motion->count, 6);
    EXPECT_EQ(cell->count, 1);
    EXPECT_EQ(motion->faultId, 1u);
    EXPECT_EQ(cell->faultId, 2u);
    EXPECT_EQ(s.recordId, 7u);
}

TEST(FaultRecorder, CountSaturates)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, 1);
    f.rec.rows[0].count = 0xFFFE;
    reseal(f.rec);
    f.fr().record(FaultKind::OperationTimeout, 1);
    f.fr().record(FaultKind::OperationTimeout, 1);
    EXPECT_EQ(f.rec.rows[0].count, 0xFFFF);
}

// Ch3 1: the old record kept the detail of the first fault only. A service that
// gave up after an earlier ordinary fault keeps its identity.
TEST(FaultRecorder, ServiceDegradedAfterEarlierOrdinaryFaultRetainsServiceIdentity)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));
    const auto s = f.fr().freezeForReport();
    EXPECT_NE(rowOf(s, FaultKind::ServiceDegraded, op(OperationKind::MotionRead)), nullptr);
    EXPECT_NE(rowOf(s, FaultKind::OperationTimeout, op(OperationKind::GnssFix)), nullptr);
}

TEST(FaultRecorder, IdAllocationSurvivesEmptyTableAndRestart)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, 1);
    f.fr().record(FaultKind::OperationTimeout, 2);
    const auto s = f.fr().freezeForReport();
    f.fr().markReported(f.rec.recordId, idsOf(s));
    EXPECT_FALSE(f.fr().hasOutstandingRows());   // the table is empty

    f.boot();
    f.fr().record(FaultKind::OperationTimeout, 1);   // same kind + detail as id 1
    const auto s2 = f.fr().freezeForReport();
    ASSERT_EQ(s2.rowCount, 1);
    EXPECT_EQ(s2.rows[0].faultId, 3u) << "an id is never reused within a life";
}

TEST(FaultRecorder, IdWrapCannotReuseIdentity)
{
    Fix f;
    f.rec.nextFaultId = 0xFFFFFFFEu;
    reseal(f.rec);
    f.fr().record(FaultKind::OperationTimeout, 1);   // takes the last id
    f.fr().record(FaultKind::OperationTimeout, 2);   // none left: overflow
    EXPECT_EQ(f.rec.rows[0].faultId, 0xFFFFFFFEu);
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Live), 1);
    EXPECT_EQ(f.rec.live.overflowCount, 1);
    EXPECT_EQ(f.rec.nextFaultId, 0xFFFFFFFFu) << "never wraps to an id already used";
}

// --- freeze and ack ----------------------------------------------------------

// Scenario 3: a fault during the session must not vanish with the ack of the
// report that did not carry it -- another fault, and a repeat of the same one.
TEST(FaultRecorder, FaultDuringSessionSurvivesAck)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::PmuRead));
    const auto s = f.fr().freezeForReport();   // the session starts

    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::ModemAttach));   // another
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::PmuRead));       // the same again

    f.fr().markReported(s.recordId, idsOf(s));   // the server's ack
    ASSERT_TRUE(f.fr().hasOutstandingRows());
    const auto next = f.fr().freezeForReport();
    ASSERT_EQ(next.rowCount, 2);
    const FaultRow* pmu = rowOf(next, FaultKind::OperationTimeout, op(OperationKind::PmuRead));
    ASSERT_NE(pmu, nullptr);
    EXPECT_EQ(pmu->count, 1);
    EXPECT_NE(pmu->faultId, s.rows[0].faultId) << "a new row, not the acknowledged one";
    EXPECT_NE(rowOf(next, FaultKind::OperationTimeout, op(OperationKind::ModemAttach)), nullptr);
}

// The freeze and the copy are one step (Ch3 11.3): a fault right after the
// freeze is a new live row, not part of the snapshot and not lost.
TEST(FaultRecorder, RecordBetweenSnapshotAndFreezeCannotDisappear)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, 1);
    const auto s = f.fr().freezeForReport();
    f.fr().record(FaultKind::OperationTimeout, 1);   // right after
    ASSERT_EQ(s.rowCount, 1);
    EXPECT_EQ(s.rows[0].count, 1);
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Frozen), 1);
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Live), 1);
    f.fr().markReported(s.recordId, idsOf(s));
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Live), 1);
}

// Scenario 4: no ack -- the same rows go again, with the same ids, so the server
// can count them once.
TEST(FaultRecorder, UnackedRowsResentWithSameIds)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::PmuRead));
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::PmuRead));
    const auto first = f.fr().freezeForReport();
    f.fr().record(FaultKind::SourceLimit, 3);   // a new one meanwhile
    const auto second = f.fr().freezeForReport();

    ASSERT_EQ(second.rowCount, 2);
    const FaultRow* pmu = rowOf(second, FaultKind::OperationTimeout, op(OperationKind::PmuRead));
    ASSERT_NE(pmu, nullptr);
    EXPECT_EQ(pmu->faultId, first.rows[0].faultId);
    EXPECT_EQ(pmu->count, 2) << "a frozen row is resent unchanged";
}

TEST(FaultRecorder, ResetAfterFreezeResendsIdenticalRows)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::ModemAttach));
    const auto before = f.fr().freezeForReport();
    f.boot();   // a watchdog reset in the middle of the session
    const auto after = f.fr().freezeForReport();
    ASSERT_EQ(after.rowCount, 1);
    EXPECT_EQ(after.recordId, before.recordId);
    EXPECT_EQ(after.rows[0].faultId, before.rows[0].faultId);
    EXPECT_EQ(after.rows[0].count, before.rows[0].count);
}

TEST(FaultRecorder, OldRecordAckCannotRemoveCurrentRows)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, 1);
    const auto old = f.fr().freezeForReport();   // life 7
    losePower(f.rec);
    f.boot();                                     // life 8
    f.fr().record(FaultKind::OperationTimeout, 1);
    const auto now = f.fr().freezeForReport();
    ASSERT_EQ(now.rows[0].faultId, old.rows[0].faultId) << "same id, other life";

    f.fr().markReported(old.recordId, idsOf(old));   // a late ack of life 7
    EXPECT_TRUE(f.fr().hasOutstandingRows());
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Frozen), 1);
}

TEST(FaultRecorder, PartialAndDuplicateAcksAreIdempotent)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, 1);
    f.fr().record(FaultKind::OperationTimeout, 2);
    f.fr().record(FaultKind::OperationTimeout, 3);
    const auto s = f.fr().freezeForReport();
    const uint32_t first[] = {s.rows[0].faultId};
    f.fr().markReported(s.recordId, first);
    f.fr().markReported(s.recordId, first);           // a repeat
    const uint32_t unknown[] = {12345u};
    f.fr().markReported(s.recordId, unknown);         // an id it never had
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Frozen), 2);

    f.fr().markReported(s.recordId, idsOf(s));        // all, the first again among them
    EXPECT_FALSE(f.fr().hasOutstandingRows());
}

TEST(FaultRecorder, AckLeavesALiveRowWithTheSameIdAlone)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, 1);   // id 1, live
    const uint32_t ids[] = {1u};
    f.fr().markReported(f.rec.recordId, ids);        // never sent: not acknowledged
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Live), 1);
}

// --- urgency (Ch3 10.4) -----------------------------------------------------

TEST(FaultRecorder, OnlyDegradingKindsAreUrgent)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    EXPECT_TRUE(f.fr().hasOutstandingRows());
    EXPECT_FALSE(f.fr().hasNewDegradingRows());
    f.fr().record(FaultKind::SafeMode, 0);
    EXPECT_TRUE(f.fr().hasNewDegradingRows());
}

// Scenario 6: a degrading row sent and waiting for its ack does not make a
// later ordinary fault urgent.
TEST(FaultRecorder, SentUnackedDegradingRowDoesNotMakeOrdinaryFaultUrgent)
{
    Fix f;
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));
    f.fr().freezeForReport();   // sent, no ack
    EXPECT_FALSE(f.fr().hasNewDegradingRows());
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    EXPECT_FALSE(f.fr().hasNewDegradingRows());
    EXPECT_TRUE(f.fr().hasOutstandingRows());
}

TEST(FaultRecorder, NewDegradingOccurrenceWhilePreviousRowAwaitsAckIsUrgent)
{
    Fix f;
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));
    f.fr().freezeForReport();   // sent, no ack
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));   // again
    EXPECT_TRUE(f.fr().hasNewDegradingRows());
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Frozen), 1);
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Live), 1);
}

// --- overflow (Ch3 11.6) ----------------------------------------------------

TEST(FaultRecorder, TableFullCountsOverflow)
{
    Fix f;
    fillTable(f.fr());
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::CellScan));
    EXPECT_EQ(f.rec.live.overflowCount, 2);
    EXPECT_EQ(f.rec.newDegradedMask, 0u);
    EXPECT_FALSE(f.fr().hasNewDegradingRows());

    const auto s = f.fr().freezeForReport();
    EXPECT_EQ(s.rowCount, kFaultRowCount);
    EXPECT_EQ(s.accumulators.overflowCount, 2) << "the server sees how many were lost";
}

TEST(FaultRecorder, TableFullWhileOverflowRowAwaitsAck)
{
    Fix f;
    fillTable(f.fr());
    f.fr().record(FaultKind::OperationTimeout, 1);   // overflow
    const auto s = f.fr().freezeForReport();        // all frozen, overflow frozen
    f.fr().record(FaultKind::OperationTimeout, 2);   // still full: overflow again
    EXPECT_EQ(f.rec.live.overflowCount, 1);
    EXPECT_EQ(f.rec.frozen.overflowCount, 1);
    EXPECT_TRUE(f.fr().hasOutstandingRows());

    f.fr().markReported(s.recordId, idsOf(s));
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Free), static_cast<int>(kFaultRowCount));
    EXPECT_EQ(f.rec.live.overflowCount, 1) << "the overflow after the freeze is still to send";
    EXPECT_TRUE(f.fr().hasOutstandingRows());
    f.fr().record(FaultKind::OperationTimeout, 3);   // rows free again
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Live), 1);
}

TEST(FaultRecorder, DegradingFaultWhileFullRetainsUrgencyAndIdentity)
{
    Fix f;
    fillTable(f.fr());
    const uint32_t newestOrdinary = f.rec.nextFaultId - 1;
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));

    // It took over the newest live ordinary row; that row's faults are counted.
    EXPECT_EQ(f.rec.live.overflowCount, 1);
    bool evictedGone = true;
    for (const FaultRow& row : f.rec.rows)
    {
        if (row.faultId == newestOrdinary)
        {
            evictedGone = false;
        }
    }
    EXPECT_TRUE(evictedGone);
    EXPECT_TRUE(f.fr().hasNewDegradingRows());
    const auto s = f.fr().freezeForReport();
    EXPECT_NE(rowOf(s, FaultKind::ServiceDegraded, op(OperationKind::MotionRead)), nullptr);
}

// The newest live row is itself degrading: it must not be taken over -- only
// an ordinary row may give its place (Ch3 11.6).
TEST(FaultRecorder, DegradingFaultNeverTakesOverAnotherDegradingRow)
{
    Fix f;
    for (uint16_t d = 0; d < kFaultRowCount - 1; ++d)
    {
        f.fr().record(FaultKind::StaleTimerEntry, d);
    }
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));   // the newest row
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));      // table full

    const auto s = f.fr().freezeForReport();
    EXPECT_NE(rowOf(s, FaultKind::ServiceDegraded, op(OperationKind::MotionRead)), nullptr);
    EXPECT_NE(rowOf(s, FaultKind::ServiceDegraded, op(OperationKind::PmuRead)), nullptr);
    EXPECT_EQ(s.accumulators.overflowCount, 1) << "one ordinary row gave its place";
    EXPECT_EQ(s.degradedMask, 0u);
}

TEST(FaultRecorder, DegradingFaultWhileFullOfFrozenRowsSetsItsOverflowBit)
{
    Fix f;
    fillTable(f.fr());
    f.fr().freezeForReport();   // every row frozen: nothing may be taken over
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    f.fr().record(FaultKind::SafeMode, 0);
    EXPECT_EQ(f.rec.live.overflowCount, 2);
    EXPECT_EQ(f.rec.newDegradedMask, (1u << op(OperationKind::PmuRead)) | kOtherDegradingOverflowBit);
    EXPECT_TRUE(f.fr().hasNewDegradingRows());
    EXPECT_TRUE(f.fr().hasOutstandingRows());
}

// --- the degraded mask (A2b review, R6-1) ------------------------------------

// The reviewer's sequence: every row frozen, the counts awaiting their ack;
// a service gives up. Its bit goes in the very next report, and once frozen
// it is no longer "new" -- no storm of urgent sessions.
TEST(FaultRecorder, NewDegradedBitIsNotHeldBackByUnackedCounts)
{
    Fix f;
    fillTable(f.fr());
    f.fr().record(FaultKind::OperationTimeout, 1);    // overflow: a count
    const auto a = f.fr().freezeForReport();          // report A, ack lost
    ASSERT_NE(a.accumulatorsId, 0u);
    EXPECT_EQ(a.degradedMaskId, 0u);

    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    ASSERT_TRUE(f.fr().hasNewDegradingRows());
    const auto b = f.fr().freezeForReport();          // the urgent report
    EXPECT_EQ(b.accumulatorsId, a.accumulatorsId) << "the counts still wait for their ack";
    EXPECT_EQ(b.degradedMask, 1u << op(OperationKind::PmuRead)) << "the new service is in this report";
    EXPECT_NE(b.degradedMaskId, 0u);
    EXPECT_FALSE(f.fr().hasNewDegradingRows()) << "sent: not urgent any more";

    f.fr().record(FaultKind::OperationTimeout, 2);    // an ordinary fault later
    EXPECT_FALSE(f.fr().hasNewDegradingRows());
}

TEST(FaultRecorder, SentDegradedMaskGoesAgainUntilAcknowledged)
{
    Fix f;
    fillTable(f.fr());
    f.fr().freezeForReport();
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    const auto first = f.fr().freezeForReport();
    const auto again = f.fr().freezeForReport();      // no ack in between
    EXPECT_EQ(again.degradedMask, first.degradedMask);
    EXPECT_EQ(again.degradedMaskId, first.degradedMaskId) << "unchanged: the same id";
    EXPECT_TRUE(f.fr().hasOutstandingRows());

    f.fr().markReported(again.recordId, idsOf(again));
    EXPECT_EQ(f.rec.sentDegradedMask, 0u);
    EXPECT_FALSE(f.fr().hasOutstandingRows());
}

// The mask grew: a new id. A late ack of the smaller mask cannot clear the
// bigger one -- the server may not have it.
TEST(FaultRecorder, LateAckOfASmallerDegradedMaskDoesNotClearIt)
{
    Fix f;
    fillTable(f.fr());
    f.fr().freezeForReport();
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    const auto small = f.fr().freezeForReport();
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));
    const auto big = f.fr().freezeForReport();
    ASSERT_NE(big.degradedMaskId, small.degradedMaskId);
    EXPECT_EQ(big.degradedMask, (1u << op(OperationKind::PmuRead)) | (1u << op(OperationKind::MotionRead)));

    const uint32_t lateAck[] = {small.degradedMaskId};
    f.fr().markReported(small.recordId, lateAck);
    EXPECT_EQ(f.rec.sentDegradedMask, big.degradedMask);

    const uint32_t ack[] = {big.degradedMaskId};
    f.fr().markReported(big.recordId, ack);
    EXPECT_EQ(f.rec.sentDegradedMask, 0u);
}

// Rows and counts acknowledged, the mask not (its id was missing from the
// ack): there is still something to report -- the report timer must not end
// the series with a service the server may not know about.
TEST(FaultRecorder, UnacknowledgedDegradedMaskAloneIsOutstanding)
{
    Fix f;
    fillTable(f.fr());
    f.fr().freezeForReport();
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    const auto s = f.fr().freezeForReport();
    std::vector<uint32_t> allButMask = idsOf(s);
    allButMask.erase(std::remove(allButMask.begin(), allButMask.end(), s.degradedMaskId), allButMask.end());
    f.fr().markReported(s.recordId, allButMask);
    ASSERT_EQ(rowsIn(f.rec, FaultRowState::Free), static_cast<int>(kFaultRowCount));
    ASSERT_EQ(f.rec.frozenId, 0u);
    EXPECT_TRUE(f.fr().hasOutstandingRows());
}

// A bit already sent and not acknowledged: the same failure again is not new.
TEST(FaultRecorder, RepeatedDegradedBitKeepsTheMaskAndItsId)
{
    Fix f;
    fillTable(f.fr());
    f.fr().freezeForReport();
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    const auto first = f.fr().freezeForReport();
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    EXPECT_TRUE(f.fr().hasNewDegradingRows()) << "a new occurrence is urgent once";
    const auto second = f.fr().freezeForReport();
    EXPECT_EQ(second.degradedMaskId, first.degradedMaskId) << "the mask did not grow";
    EXPECT_FALSE(f.fr().hasNewDegradingRows());
}

// --- unknown lives (A2b review, R6-2) ----------------------------------------

// The reviewer's sequence: two unknown lives in one run; a late ack of the
// first must not remove a row of the second.
TEST(FaultRecorder, TwoUnknownLivesDoNotShareIds)
{
    Board b;
    b.lives.broken = true;
    FaultRecorder fr{b.rec, b.crumb, b.cs, b.port, b.lives, b.random};
    fr.initialize(startAfter(ResetReason::PowerOn));
    fr.record(FaultKind::OperationTimeout, 1);
    const auto a = fr.freezeForReport();            // life X, row 1; the ack is late

    b.rec.rows[0].count = 60000;                     // the record goes bad, no reset
    fr.record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    const auto bSnap = fr.freezeForReport();        // life Y, row 1
    ASSERT_TRUE(isUnknownLife(a.recordId));
    ASSERT_TRUE(isUnknownLife(bSnap.recordId));
    ASSERT_NE(a.recordId, bSnap.recordId);
    ASSERT_EQ(a.rows[0].faultId, bSnap.rows[0].faultId) << "the same id in both lives";

    fr.markReported(a.recordId, idsOf(a));          // the late ack of life X
    EXPECT_TRUE(fr.hasOutstandingRows()) << "life Y's row survived";
    EXPECT_EQ(rowsIn(b.rec, FaultRowState::Frozen), 1);
}

TEST(FaultRecorder, CountedLivesNeverLookUnknown)
{
    Fix f;
    EXPECT_FALSE(isUnknownLife(f.rec.recordId));
    f.b.lives.next = kUnknownLifeBit;                // a counter run into the unknown range
    losePower(f.rec);
    f.boot();
    EXPECT_TRUE(isUnknownLife(f.rec.recordId)) << "taken as unknown, not as a counted life";
    EXPECT_NE(f.rec.recordId, kUnknownLifeBit) << "a random number, not the counter's value";
}

// --- health accumulators (Ch3 11.7) ------------------------------------------

TEST(FaultRecorder, HealthCountersDoNotRingAndSaturate)
{
    Fix f;
    f.fr().noteGuardLateness(1'500'000);
    f.fr().noteGuardLateness(400'000);
    f.fr().noteGuardLateness(400'000'000);   // 400 s: saturates at 65 535 ms
    EXPECT_EQ(f.b.wake.ringCount, 0);
    EXPECT_FALSE(f.b.port.nonEmpty());
    EXPECT_FALSE(f.fr().hasOutstandingRows()) << "they do not start a report";
    const auto s = f.fr().freezeForReport();
    EXPECT_EQ(s.accumulators.maxGuardLateMs, 0xFFFF);
}

TEST(FaultRecorder, HealthValueMeasuredDuringSessionSurvivesAck)
{
    Fix f;
    f.fr().noteGuardLateness(2'000'000);
    const auto s = f.fr().freezeForReport();
    f.fr().noteGuardLateness(700'000);       // during the session
    f.fr().markReported(s.recordId, idsOf(s));
    EXPECT_EQ(f.rec.frozen.maxGuardLateMs, 0);
    EXPECT_EQ(f.rec.live.maxGuardLateMs, 700);
}

// Spec change log 4.14, scenario 1: an unacknowledged set goes again unchanged
// with the same id; the values measured meanwhile wait for the next report.
// Adding them in would make the server count the old part twice.
TEST(FaultRecorder, UnackedAccumulatorsResentUnchangedWithTheirId)
{
    Fix f;
    fillTable(f.fr());
    for (int i = 0; i < 5; ++i)
    {
        f.fr().record(FaultKind::OperationTimeout, 1);   // 5 lost to overflow
    }
    const auto a = f.fr().freezeForReport();   // report A, ack lost
    ASSERT_NE(a.accumulatorsId, 0u);
    EXPECT_EQ(a.accumulators.overflowCount, 5);

    for (int i = 0; i < 3; ++i)
    {
        f.fr().record(FaultKind::OperationTimeout, 2);   // 3 more lost
    }
    const auto b = f.fr().freezeForReport();   // report B
    EXPECT_EQ(b.accumulatorsId, a.accumulatorsId);
    EXPECT_EQ(b.accumulators.overflowCount, 5) << "not 8: the server already holds 5";
    EXPECT_EQ(f.rec.live.overflowCount, 3);

    f.fr().markReported(b.recordId, idsOf(b));   // acknowledged at last
    const auto c = f.fr().freezeForReport();
    EXPECT_NE(c.accumulatorsId, a.accumulatorsId) << "a new set, a new id";
    EXPECT_EQ(c.accumulators.overflowCount, 3);
}

// Scenario 2: a late ack of an older report names other ids and cannot clear
// a set the server may not have.
TEST(FaultRecorder, AckWithoutTheAccumulatorsIdLeavesThemFrozen)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, 1);
    const auto rowsOnly = f.fr().freezeForReport();   // no accumulators yet
    EXPECT_EQ(rowsOnly.accumulatorsId, 0u);
    f.fr().noteGuardLateness(1'000'000);
    const auto withSet = f.fr().freezeForReport();
    ASSERT_NE(withSet.accumulatorsId, 0u);

    f.fr().markReported(rowsOnly.recordId, idsOf(rowsOnly));   // the late ack
    EXPECT_EQ(f.rec.frozenId, withSet.accumulatorsId);
    EXPECT_EQ(f.rec.frozen.maxGuardLateMs, 1000);
}

TEST(FaultRecorder, NothingMeasuredMeansNoAccumulatorsInTheReport)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, 1);
    const auto s = f.fr().freezeForReport();
    EXPECT_EQ(s.accumulatorsId, 0u);
    EXPECT_EQ(f.rec.nextFaultId, 2u) << "no id spent on an empty set";
}

TEST(FaultRecorder, UnacknowledgedFrozenOverflowIsStillOutstanding)
{
    Fix f;
    fillTable(f.fr());
    f.fr().record(FaultKind::OperationTimeout, 1);   // overflow
    const auto s = f.fr().freezeForReport();
    std::vector<uint32_t> allRows;
    for (uint8_t i = 0; i < s.rowCount; ++i)
    {
        allRows.push_back(s.rows[i].faultId);
    }
    f.fr().markReported(s.recordId, allRows);   // rows acknowledged, the set not
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Free), static_cast<int>(kFaultRowCount));
    EXPECT_TRUE(f.fr().hasOutstandingRows()) << "the lost-faults count still has to reach the server";
}

TEST(FaultRecorder, FrozenHealthCountersAloneDoNotStartAReport)
{
    Fix f;
    f.fr().noteGuardLateness(1'000'000);
    f.fr().freezeForReport();   // the set is frozen, no ack
    EXPECT_FALSE(f.fr().hasOutstandingRows());
}

// --- breadcrumb ---------------------------------------------------------------

namespace {

void handleSomething(FaultRecorder& fr)
{
    fr.beginHandling(static_cast<EventType>(5), static_cast<State>(1), static_cast<Movement>(2),
                     static_cast<PowerMode>(0));
}

} // namespace

TEST(FaultRecorder, BreadcrumbOnlyForWatchdogOrPanic)
{
    {
        Fix f;
        handleSomething(f.fr());
        f.boot(ResetReason::Watchdog);
        const auto at = f.fr().breadcrumbAtReset();
        ASSERT_TRUE(at.has_value());
        EXPECT_EQ(at->eventType, 5);
        EXPECT_EQ(at->state, 1);
        EXPECT_EQ(at->movement, 2);
        EXPECT_FALSE(f.b.crumb.active);   // cleared after reading
    }
    {
        Fix f;
        handleSomething(f.fr());
        f.boot(ResetReason::Panic);
        EXPECT_TRUE(f.fr().breadcrumbAtReset().has_value());
    }
    {
        Fix f;
        handleSomething(f.fr());
        f.boot(ResetReason::DeepSleepWake);
        EXPECT_FALSE(f.fr().breadcrumbAtReset().has_value());   // not a hang path
        EXPECT_FALSE(f.b.crumb.active);                          // cleared in any case
    }
    {
        Fix f;
        handleSomething(f.fr());
        f.fr().endHandling();   // finished cleanly
        f.boot(ResetReason::Watchdog);
        EXPECT_FALSE(f.fr().breadcrumbAtReset().has_value());   // not active
    }
}

// The breadcrumb's magic includes the image's fingerprint: one written by
// another build -- a rollback, a cable flash -- reads as none, and is left
// as it is.
TEST(FaultRecorder, BreadcrumbOfAnotherImageIsNotRead)
{
    Fix f;
    handleSomething(f.fr());
    const Breadcrumb before = f.b.crumb;
    f.boot(ResetReason::Watchdog, kOtherImage);
    EXPECT_FALSE(f.fr().breadcrumbAtReset().has_value());
    EXPECT_EQ(std::memcmp(&before, &f.b.crumb, sizeof before), 0) << "a breadcrumb that is not ours is not touched";
}

TEST(FaultRecorder, BreadcrumbCarriesTheImagesMagic)
{
    Fix f;
    handleSomething(f.fr());
    EXPECT_EQ(f.b.crumb.magic, FaultRecorder::kCrumbMagic ^ 0xD4C3B2A1u);
    f.boot(ResetReason::PowerOn, kOtherImage);
    handleSomething(f.fr());
    EXPECT_EQ(f.b.crumb.magic, FaultRecorder::kCrumbMagic ^ 0x44332211u);
}

// --- the doorbell: only for a new row or a new degraded bit ------------------

TEST(FaultRecorder, RepeatOfALiveRowDoesNotRing)
{
    Fix f;
    f.fr().record(FaultKind::SnapshotNotWritten, 0x1105);
    ASSERT_EQ(f.b.wake.ringCount, 1);
    f.b.port.take();
    f.fr().record(FaultKind::SnapshotNotWritten, 0x1105);   // every attempt to sleep, dead flash
    f.fr().record(FaultKind::SnapshotNotWritten, 0x1105);
    EXPECT_EQ(f.b.wake.ringCount, 1);
    EXPECT_FALSE(f.b.port.nonEmpty()) << "nothing new: the sleep must not be cancelled";
    EXPECT_EQ(f.rec.rows[0].count, 3);
}

TEST(FaultRecorder, AnotherDetailIsANewRowAndRings)
{
    Fix f;
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    f.fr().record(FaultKind::OperationTimeout, op(OperationKind::PmuRead));
    EXPECT_EQ(f.b.wake.ringCount, 2);
    EXPECT_EQ(rowsIn(f.rec, FaultRowState::Live), 2);
}

TEST(FaultRecorder, TheSameFaultAfterTheFreezeRingsAgain)
{
    Fix f;
    f.fr().record(FaultKind::SnapshotNotWritten, 0x1105);
    f.fr().freezeForReport();
    f.fr().record(FaultKind::SnapshotNotWritten, 0x1105);   // a new live row
    EXPECT_EQ(f.b.wake.ringCount, 2);
}

namespace {

void fillAllRows(Fix& f, FaultKind kind)
{
    for (uint16_t i = 0; i < kFaultRowCount; ++i)
    {
        f.fr().record(kind, i);
    }
}

} // namespace

TEST(FaultRecorder, ANewDegradedBitRingsARepeatedOneDoesNot)
{
    Fix f;
    fillAllRows(f, FaultKind::SafeMode);   // all rows urgent: nothing to take over
    const int rings = f.b.wake.ringCount;
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    EXPECT_EQ(f.b.wake.ringCount, rings + 1) << "a new bit: the machine must hear of it";
    f.fr().record(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    EXPECT_EQ(f.b.wake.ringCount, rings + 1) << "the bit is already set";
}

TEST(FaultRecorder, OrdinaryOverflowDoesNotRing)
{
    Fix f;
    fillAllRows(f, FaultKind::OperationTimeout);
    const int rings = f.b.wake.ringCount;
    f.fr().record(FaultKind::SourceLimit, 3);
    EXPECT_EQ(f.b.wake.ringCount, rings);
    const auto s = f.fr().freezeForReport();
    EXPECT_EQ(s.accumulators.overflowCount, 1);
}

TEST(FaultRecorder, AnUrgentFaultTakingOverARowRings)
{
    Fix f;
    fillAllRows(f, FaultKind::OperationTimeout);
    const int rings = f.b.wake.ringCount;
    f.fr().record(FaultKind::SafeMode, 3);
    EXPECT_EQ(f.b.wake.ringCount, rings + 1);
}

// --- values of a newer image, after a rollback -------------------------------

namespace {

// A record as a newer image could leave it: values appended at the end of an
// enumeration keep the format, so the magic and the CRC are good.
void writeRowOfNewerImage(Fix& f, int index, uint8_t kind, uint8_t state, uint16_t detail, uint16_t count)
{
    FaultRow& row = f.rec.rows[index];
    row.faultId = 100 + static_cast<uint32_t>(index);
    std::memcpy(&row.kind, &kind, 1);
    std::memcpy(&row.state, &state, 1);
    row.detail = detail;
    row.count = count;
    f.rec.nextFaultId = std::max(f.rec.nextFaultId, row.faultId + 1);   // as a newer image left it
    reseal(f.rec);
}

} // namespace

TEST(FaultRecorder, ARowOfAnUnknownKindGoesToTheOverflowAsUrgent)
{
    Fix f;
    writeRowOfNewerImage(f, 0, static_cast<uint8_t>(kFaultKindCount), static_cast<uint8_t>(FaultRowState::Live), 0, 40);
    f.boot(ResetReason::Software);
    EXPECT_EQ(f.rec.rows[0].state, FaultRowState::Free);
    EXPECT_TRUE(f.fr().hasNewDegradingRows()) << "unknown counts as urgent";
    const auto s = f.fr().freezeForReport();
    EXPECT_EQ(s.rowCount, 0);
    EXPECT_EQ(s.accumulators.overflowCount, 40) << "its faults, not one";
    EXPECT_EQ(s.degradedMask, kOtherDegradingOverflowBit);
}

// A row in a state this image does not know may already have been reported:
// it is dropped without moving its faults, so they are never counted twice.
TEST(FaultRecorder, ARowOfAnUnknownStateIsDroppedWithoutItsCount)
{
    Fix f;
    writeRowOfNewerImage(f, 0, static_cast<uint8_t>(FaultKind::SourceLimit), 3, 0, 7);
    f.boot(ResetReason::Software);
    EXPECT_EQ(f.rec.rows[0].state, FaultRowState::Free);
    EXPECT_TRUE(f.fr().hasNewDegradingRows()) << "unknown counts as urgent";
    EXPECT_EQ(f.rec.live.overflowCount, 0);
}

// A newer image froze a row of its new kind into a report; the server stored
// and counted it, but its acknowledgement was lost; then the image was rolled
// back. Moving the 40 faults to the overflow would send them again under a new
// number, and the server would count 80.
TEST(FaultRecorder, AFrozenRowOfAnUnknownKindIsNotCountedTwiceAfterARollback)
{
    Fix f;
    writeRowOfNewerImage(f, 0, static_cast<uint8_t>(kFaultKindCount), static_cast<uint8_t>(FaultRowState::Frozen), 0, 40);
    f.boot(ResetReason::Software);
    EXPECT_EQ(f.rec.rows[0].state, FaultRowState::Free);
    EXPECT_TRUE(f.fr().hasNewDegradingRows()) << "the server still hears of something urgent";
    const auto s = f.fr().freezeForReport();
    EXPECT_EQ(s.rowCount, 0);
    EXPECT_EQ(s.accumulators.overflowCount, 0) << "the 40 may already be counted under their own number";
    EXPECT_EQ(s.degradedMask, kOtherDegradingOverflowBit);
}

TEST(FaultRecorder, AnUnknownDetailBecomesNotSet)
{
    Fix f;
    const uint8_t live = static_cast<uint8_t>(FaultRowState::Live);
    writeRowOfNewerImage(f, 0, static_cast<uint8_t>(FaultKind::OperationTimeout), live,
                         static_cast<uint16_t>(kOperationKindCount), 1);
    writeRowOfNewerImage(f, 1, static_cast<uint8_t>(FaultKind::SourceLimit), live,
                         static_cast<uint16_t>(kEventTypeCount + 2), 1);
    writeRowOfNewerImage(f, 2, static_cast<uint8_t>(FaultKind::WatchdogReset), live, 0x0109, 1);
    writeRowOfNewerImage(f, 3, static_cast<uint8_t>(FaultKind::ContractViolation), live,
                         static_cast<uint16_t>(kContractViolationKindCount), 1);
    writeRowOfNewerImage(f, 4, static_cast<uint8_t>(FaultKind::AwakeLimit), live, 108, 1);
    f.boot(ResetReason::Software);
    for (int i = 0; i < 5; ++i)
    {
        EXPECT_EQ(f.rec.rows[i].detail, kDetailNotSet) << "row " << i;
        EXPECT_EQ(f.rec.rows[i].state, FaultRowState::Live) << "the row stays";
    }
    EXPECT_FALSE(f.fr().hasNewDegradingRows()) << "known ordinary kinds stay ordinary";
}

TEST(FaultRecorder, KnownValuesAndCodesAreKept)
{
    Fix f;
    const uint8_t live = static_cast<uint8_t>(FaultRowState::Live);
    writeRowOfNewerImage(f, 0, static_cast<uint8_t>(FaultKind::OperationTimeout), live, op(OperationKind::PmuRead), 2);
    writeRowOfNewerImage(f, 1, static_cast<uint8_t>(FaultKind::SnapshotLost), live, 0xFFFF, 1);   // ESP_FAIL
    writeRowOfNewerImage(f, 2, static_cast<uint8_t>(FaultKind::WatchdogReset), live,
                         static_cast<uint16_t>(ResetReason::Watchdog), 1);
    const FaultRecordData before = f.rec;
    f.boot(ResetReason::Software);
    EXPECT_EQ(std::memcmp(&before, &f.rec, sizeof before), 0) << "nothing to replace, nothing changed";
}

TEST(FaultRecorder, UnknownSnapshotFieldBitsAreCleared)
{
    Fix f;
    const uint16_t known = static_cast<uint16_t>(1u << 2);
    writeRowOfNewerImage(f, 0, static_cast<uint8_t>(FaultKind::SnapshotPartial),
                         static_cast<uint8_t>(FaultRowState::Live),
                         static_cast<uint16_t>(known | (1u << kSnapshotFieldCount)), 1);
    f.boot(ResetReason::Software);
    EXPECT_EQ(f.rec.rows[0].detail, known);
}

TEST(FaultRecorder, UnknownDegradedBitsMoveToBit31)
{
    Fix f;
    f.rec.newDegradedMask = (1u << kOperationKindCount) | 1u;
    f.rec.sentDegradedMask = 1u << 30;
    f.rec.sentDegradedId = 5;
    f.rec.nextFaultId = 6;   // as a newer image left it
    reseal(f.rec);
    f.boot(ResetReason::Software);
    EXPECT_EQ(f.rec.newDegradedMask, kOtherDegradingOverflowBit | 1u);
    EXPECT_EQ(f.rec.sentDegradedMask, kOtherDegradingOverflowBit);
    EXPECT_EQ(f.rec.crc, crc32(&f.rec, offsetof(FaultRecordData, crc))) << "resealed";
}
