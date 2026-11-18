// normalizeStoredRecord() on its own: the values a newer image may leave in
// the fault record before a rollback, at the edge of each family.
#include "core/Event.h"
#include "core/ResetReason.h"
#include "core/loop/FaultDetail.h"
#include "core/loop/FaultKind.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/TimerTableData.h"
#include "loop/FaultRecordCompatibility.h"
#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>

using namespace ubisum;

namespace {

// One live row as a newer image could leave it; nextFaultId above its number.
FaultRecordData recordWithRow(FaultKind kind, uint16_t detail)
{
    FaultRecordData rec;
    rec.rows[0].faultId = 1;
    rec.rows[0].kind = kind;
    rec.rows[0].state = FaultRowState::Live;
    rec.rows[0].detail = detail;
    rec.rows[0].count = 1;
    rec.nextFaultId = 2;
    return rec;
}

uint16_t detailAfter(FaultKind kind, uint16_t detail)
{
    FaultRecordData rec = recordWithRow(kind, detail);
    normalizeStoredRecord(rec);
    return rec.rows[0].detail;
}

struct Family {
    const char* name;
    FaultKind   kind;
    uint32_t    count;   // valid details are 0 ... count - 1
};

}  // namespace

// For each enumeration or index family: the last valid value is kept, the
// first invalid one becomes kDetailNotSet, and kDetailNotSet stays.
TEST(FaultRecordCompatibility, EachDetailFamilyAtItsEdge)
{
    const Family families[] = {
        {"SourceLimit", FaultKind::SourceLimit, static_cast<uint32_t>(kEventTypeCount)},
        {"OperationTimeout", FaultKind::OperationTimeout, static_cast<uint32_t>(kOperationKindCount)},
        {"ServiceDegraded", FaultKind::ServiceDegraded, static_cast<uint32_t>(kOperationKindCount)},
        {"AwakeLimit", FaultKind::AwakeLimit, kAwakeLimitDetails},
        {"StaleTimerEntry", FaultKind::StaleTimerEntry, static_cast<uint32_t>(kTimerEntryCount)},
        {"ContractViolation", FaultKind::ContractViolation, static_cast<uint32_t>(kContractViolationKindCount)},
        {"StateMachineError", FaultKind::StateMachineError, static_cast<uint32_t>(kStateMachineErrorKindCount)},
    };
    for (const Family& family : families)
    {
        const auto last = static_cast<uint16_t>(family.count - 1);
        const auto first = static_cast<uint16_t>(family.count);
        EXPECT_EQ(detailAfter(family.kind, last), last) << family.name;
        EXPECT_EQ(detailAfter(family.kind, first), kDetailNotSet) << family.name;
        EXPECT_EQ(detailAfter(family.kind, kDetailNotSet), kDetailNotSet) << family.name;
    }
}

// A reset detail is checked at its full width: 0x0103 is not Watchdog.
TEST(FaultRecordCompatibility, ResetDetailsAtTheirEdge)
{
    for (FaultKind kind : {FaultKind::WatchdogReset, FaultKind::PanicReset})
    {
        EXPECT_EQ(detailAfter(kind, static_cast<uint16_t>(ResetReason::Other)), static_cast<uint16_t>(ResetReason::Other));
        EXPECT_EQ(detailAfter(kind, static_cast<uint16_t>(static_cast<uint16_t>(ResetReason::Other) + 1)), kDetailNotSet);
        EXPECT_EQ(detailAfter(kind, static_cast<uint16_t>(0x0100 | static_cast<uint16_t>(ResetReason::Watchdog))), kDetailNotSet);
    }
}

// Error codes and numbers keep any value, 0xFFFF (ESP_FAIL) included.
TEST(FaultRecordCompatibility, CodesAndNumbersAreKept)
{
    for (FaultKind kind : {FaultKind::SafeMode, FaultKind::StorageReadFailed, FaultKind::StorageWriteFailed,
                           FaultKind::SnapshotLost, FaultKind::SnapshotNotWritten})
    {
        EXPECT_EQ(detailAfter(kind, 0xFFFF), 0xFFFF);
        EXPECT_EQ(detailAfter(kind, 0x1105), 0x1105);
    }
}

TEST(FaultRecordCompatibility, SnapshotPartialKeepsOnlyKnownFields)
{
    const auto all = static_cast<uint16_t>((1u << kSnapshotFieldCount) - 1);
    EXPECT_EQ(detailAfter(FaultKind::SnapshotPartial, all), all);
    EXPECT_EQ(detailAfter(FaultKind::SnapshotPartial, 0xFFFF), all);
}

TEST(FaultRecordCompatibility, DegradedMasksAtTheirEdge)
{
    FaultRecordData rec;
    const uint32_t lastKnown = 1u << (kOperationKindCount - 1);
    rec.newDegradedMask = lastKnown;
    rec.sentDegradedMask = lastKnown | (1u << kOperationKindCount);
    rec.sentDegradedId = 1;
    rec.nextFaultId = 2;
    normalizeStoredRecord(rec);
    EXPECT_EQ(rec.newDegradedMask, lastKnown);
    EXPECT_EQ(rec.sentDegradedMask, lastKnown | kOtherDegradingOverflowBit);
}

// A second start over the same record changes nothing more.
TEST(FaultRecordCompatibility, SecondPassChangesNothing)
{
    FaultRecordData rec = recordWithRow(FaultKind::OperationTimeout, static_cast<uint16_t>(kOperationKindCount));
    rec.rows[1].faultId = 2;
    const auto unknownKind = static_cast<uint8_t>(kFaultKindCount);
    std::memcpy(&rec.rows[1].kind, &unknownKind, 1);
    rec.rows[1].state = FaultRowState::Live;
    rec.rows[1].count = 9;
    rec.newDegradedMask = 1u << kOperationKindCount;
    rec.nextFaultId = 3;
    normalizeStoredRecord(rec);
    const FaultRecordData once = rec;
    normalizeStoredRecord(rec);
    EXPECT_EQ(std::memcmp(&once, &rec, sizeof rec), 0);
    EXPECT_EQ(rec.live.overflowCount, 9) << "the dropped row's faults moved once";
}
