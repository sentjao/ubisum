// The platform's NVS stores: the real code that reads and writes the records,
// over a fake NVS that answers with the codes ESP-IDF gives. What these tests
// pin is the stores' own part -- how an answer of NVS becomes Found, Absent or
// Failed, the attempts of a read, and the faults a store records itself.
#include "core/ISnapshotStore.h"
#include "core/LoadOutcome.h"
#include "core/LoadResult.h"
#include "core/MachineSnapshot.h"
#include "core/loop/Breadcrumb.h"
#include "core/loop/CrashGuardData.h"
#include "core/loop/FaultKind.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/FaultRecorder.h"
#include "core/loop/StartFacts.h"
#include "core/loop/ports/FaultEventPort.h"
#include "esp_err.h"
#include "loop/FakeCriticalSection.h"
#include "loop/FakeFaultSink.h"
#include "loop/FakeRandomSource.h"
#include "loop/FakeRecordLifeCounter.h"
#include "loop/FakeWakeSignal.h"
#include "nvs.h"
#include "platform/FakeNvs.h"
#include "platform/NvsBindingStore.h"
#include "platform/NvsCrashCounterStore.h"
#include "platform/NvsSnapshotStore.h"
#include "core/numbers/INumberStore.h"
#include "platform/NvsNumberStore.h"
#include "services/FakeLog.h"
#include <gtest/gtest.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

constexpr const char* kSnapshotKey = "snapshot";

// A clean chip for every test.
class NvsStores : public ::testing::Test {
protected:
    NvsStores() { nvs.reset(); }

    int logLines(const std::string& text) const
    {
        int n = 0;
        for (const std::string& line : log.lines)
        {
            if (line.find(text) != std::string::npos)
            {
                ++n;
            }
        }
        return n;
    }

    static MachineSnapshot guardSnapshot()
    {
        MachineSnapshot s;
        SnapshotPosition p;
        p.state = State::Guard;
        s.position = p;
        s.lastCmdSeq = 42;
        return s;
    }

    FakeNvs&      nvs = FakeNvs::instance();
    FakeLog       log;
    FakeFaultSink faults;
};

}  // namespace

// --- The snapshot: reading --------------------------------------------------

// What was written is read back.
TEST_F(NvsStores, SnapshotWrittenIsFound)
{
    NvsSnapshotStore store{ESP_OK, log, faults};
    ASSERT_TRUE(store.persist(guardSnapshot()));

    const LoadResult<MachineSnapshot> loaded = store.load();
    ASSERT_EQ(loaded.outcome(), LoadOutcome::Found);
    EXPECT_EQ(*loaded.value(), guardSnapshot());
    EXPECT_TRUE(faults.records.empty());
}

// A clean chip: the namespace is not there yet. No record, no fault.
TEST_F(NvsStores, CleanChipIsAbsent)
{
    NvsSnapshotStore store{ESP_OK, log, faults};
    EXPECT_EQ(store.load().outcome(), LoadOutcome::Absent);
    EXPECT_TRUE(faults.records.empty());
}

// A record of another format is no snapshot of this image: Absent, no fault,
// one warning in the log.
TEST_F(NvsStores, SnapshotOfAnotherFormatIsAbsent)
{
    NvsSnapshotStore store{ESP_OK, log, faults};
    MachineSnapshot other = guardSnapshot();
    other.formatVersion = kSnapshotFormat + 1;
    ASSERT_TRUE(store.persist(other));

    EXPECT_EQ(store.load().outcome(), LoadOutcome::Absent);
    EXPECT_TRUE(faults.records.empty());
    EXPECT_EQ(logLines("format"), 1);
}

// A record of our older layout -- another type, a shorter or a longer one --
// reads as no snapshot, at once: these answers are not read again.
TEST_F(NvsStores, OlderLayoutsAreAbsentWithoutAnotherAttempt)
{
    NvsSnapshotStore store{ESP_OK, log, faults};

    nvs.put(kSnapshotKey, std::vector<uint8_t>(4, 0));
    nvs.readErrors = {ESP_ERR_NVS_TYPE_MISMATCH};
    EXPECT_EQ(store.load().outcome(), LoadOutcome::Absent);
    EXPECT_EQ(nvs.reads, 1);

    nvs.put(kSnapshotKey, std::vector<uint8_t>(sizeof(MachineSnapshot) - 1, 0));
    EXPECT_EQ(store.load().outcome(), LoadOutcome::Absent);

    nvs.put(kSnapshotKey, std::vector<uint8_t>(sizeof(MachineSnapshot) + 1, 0));
    EXPECT_EQ(store.load().outcome(), LoadOutcome::Absent);

    EXPECT_EQ(nvs.reads, 3);
    EXPECT_TRUE(faults.records.empty());
    EXPECT_EQ(logLines("attempt"), 0);
}

// A read that fails once is read again: the second attempt finds the record.
// No fault; one warning tells the bench the flash failed once.
TEST_F(NvsStores, ReadThatFailsOnceIsFoundOnTheSecondAttempt)
{
    NvsSnapshotStore store{ESP_OK, log, faults};
    ASSERT_TRUE(store.persist(guardSnapshot()));
    nvs.readErrors = {ESP_ERR_NVS_INVALID_HANDLE};

    const LoadResult<MachineSnapshot> loaded = store.load();
    ASSERT_EQ(loaded.outcome(), LoadOutcome::Found);
    EXPECT_EQ(*loaded.value(), guardSnapshot());
    EXPECT_EQ(nvs.reads, 2);
    EXPECT_TRUE(faults.records.empty());
    EXPECT_EQ(logLines("attempt 1 of 3"), 1);
    EXPECT_EQ(logLines("attempt"), 1);
}

// An open that fails once is tried again too.
TEST_F(NvsStores, OpenThatFailsOnceIsFoundOnTheSecondAttempt)
{
    NvsSnapshotStore store{ESP_OK, log, faults};
    ASSERT_TRUE(store.persist(guardSnapshot()));
    nvs.openErrors = {ESP_ERR_NVS_INVALID_HANDLE};

    EXPECT_EQ(store.load().outcome(), LoadOutcome::Found);
    EXPECT_TRUE(faults.records.empty());
}

// Three failed attempts: Failed with the code, and the store records exactly
// one lost snapshot with it. The good record is still there: nothing was
// written over it.
TEST_F(NvsStores, ReadThatFailsThreeTimesIsOneLostSnapshot)
{
    NvsSnapshotStore store{ESP_OK, log, faults};
    ASSERT_TRUE(store.persist(guardSnapshot()));
    nvs.readErrors = {ESP_ERR_NVS_INVALID_HANDLE, ESP_ERR_NVS_INVALID_HANDLE, ESP_ERR_NVS_INVALID_HANDLE};

    const LoadResult<MachineSnapshot> loaded = store.load();
    EXPECT_EQ(loaded.outcome(), LoadOutcome::Failed);
    EXPECT_EQ(loaded.errorCode(), ESP_ERR_NVS_INVALID_HANDLE);
    EXPECT_FALSE(loaded.value().has_value());
    EXPECT_EQ(nvs.reads, 3);
    EXPECT_EQ(faults.count(FaultKind::SnapshotLost), 1);
    EXPECT_EQ(faults.lastDetail(FaultKind::SnapshotLost), ESP_ERR_NVS_INVALID_HANDLE);
    EXPECT_EQ(logLines("attempt"), 3);
    EXPECT_EQ(logLines("attempt 3 of 3"), 1);
    EXPECT_EQ(nvs.opens, nvs.closes) << "every handle opened is closed";
}

// NVS that did not open at boot: the store is unavailable. Failed with that
// code at once -- another attempt would give the same -- and one lost
// snapshot.
TEST_F(NvsStores, NvsThatDidNotOpenIsFailedWithoutAttempts)
{
    NvsSnapshotStore store{ESP_ERR_NVS_NOT_INITIALIZED, log, faults};

    const LoadResult<MachineSnapshot> loaded = store.load();
    EXPECT_EQ(loaded.outcome(), LoadOutcome::Failed);
    EXPECT_EQ(loaded.errorCode(), ESP_ERR_NVS_NOT_INITIALIZED);
    EXPECT_EQ(nvs.opens, 0);
    EXPECT_EQ(nvs.reads, 0);
    EXPECT_EQ(faults.count(FaultKind::SnapshotLost), 1);
    EXPECT_EQ(faults.lastDetail(FaultKind::SnapshotLost), ESP_ERR_NVS_NOT_INITIALIZED);
    EXPECT_EQ(logLines("attempt"), 0);
}

// --- The snapshot: writing --------------------------------------------------

// A failed write returns false and records a snapshot not written, with the
// code.
TEST_F(NvsStores, FailedWriteIsASnapshotNotWritten)
{
    NvsSnapshotStore store{ESP_OK, log, faults};
    nvs.writeError = ESP_ERR_NVS_NOT_ENOUGH_SPACE;

    EXPECT_FALSE(store.persist(guardSnapshot()));
    EXPECT_EQ(faults.count(FaultKind::SnapshotNotWritten), 1);
    EXPECT_EQ(faults.lastDetail(FaultKind::SnapshotNotWritten), ESP_ERR_NVS_NOT_ENOUGH_SPACE);
    EXPECT_EQ(faults.count(FaultKind::SnapshotLost), 0);
}

// Into the real fault record: two different codes are two rows; the same
// failure again only counts in its row, and rings no more.
TEST_F(NvsStores, RepeatedWriteFailuresAreOneRowPerCode)
{
    FaultRecordData       record;
    Breadcrumb            crumb;
    FakeCriticalSection   cs;
    FakeWakeSignal        wake;
    FaultEventPort        port{wake};
    FakeRecordLifeCounter lives;
    FakeRandomSource      random;
    FaultRecorder         recorder{record, crumb, cs, port, lives, random};
    recorder.initialize(StartFacts{});
    NvsSnapshotStore store{ESP_OK, log, recorder};

    nvs.writeError = ESP_ERR_NVS_NOT_ENOUGH_SPACE;
    EXPECT_FALSE(store.persist(guardSnapshot()));
    EXPECT_TRUE(port.take().has_value()) << "a new row rings";
    EXPECT_FALSE(store.persist(guardSnapshot()));
    EXPECT_FALSE(port.nonEmpty()) << "the same failure again only counts";
    nvs.writeError = ESP_ERR_NVS_INVALID_HANDLE;
    EXPECT_FALSE(store.persist(guardSnapshot()));
    EXPECT_TRUE(port.nonEmpty()) << "another code is another row";

    int rows = 0;
    for (const FaultRow& row : record.rows)
    {
        if (row.state != FaultRowState::Live || row.kind != FaultKind::SnapshotNotWritten)
            continue;
        ++rows;
        if (row.detail == ESP_ERR_NVS_NOT_ENOUGH_SPACE)
        {
            EXPECT_EQ(row.count, 2);
        }
        else
        {
            EXPECT_EQ(row.detail, ESP_ERR_NVS_INVALID_HANDLE);
            EXPECT_EQ(row.count, 1);
        }
    }
    EXPECT_EQ(rows, 2);
}

// --- The crash counter ------------------------------------------------------

// The crash counter reads through the same attempts: a read that fails once
// finds its record; three failures are Failed with the code (the crash guard
// records that fault itself).
TEST_F(NvsStores, CrashCounterReadsWithTheSameAttempts)
{
    NvsCrashCounterStore store{ESP_OK, log};
    CrashGuardData written;
    written.faultsInRow = 2;
    ASSERT_EQ(store.save(written), ESP_OK);

    nvs.readErrors = {ESP_ERR_NVS_INVALID_HANDLE};
    const LoadResult<CrashGuardData> once = store.load();
    ASSERT_EQ(once.outcome(), LoadOutcome::Found);
    EXPECT_EQ(once.value()->faultsInRow, 2);

    nvs.readErrors = {ESP_ERR_NVS_INVALID_HANDLE, ESP_ERR_NVS_INVALID_HANDLE, ESP_ERR_NVS_INVALID_HANDLE};
    const LoadResult<CrashGuardData> failed = store.load();
    EXPECT_EQ(failed.outcome(), LoadOutcome::Failed);
    EXPECT_EQ(failed.errorCode(), ESP_ERR_NVS_INVALID_HANDLE);
}

// --- The binding stub's record ----------------------------------------------

// A new device is not bound; after markBound() it is, for good.
TEST_F(NvsStores, BindingIsKeptOnceMarked)
{
    NvsBindingStore store{ESP_OK, log};
    EXPECT_FALSE(store.isBound());
    store.markBound();
    EXPECT_TRUE(store.isBound());
    EXPECT_TRUE(NvsBindingStore(ESP_OK, log).isBound()) << "a later start reads it too";
}

// A read that fails once still finds the binding.
TEST_F(NvsStores, BindingReadThatFailsOnceIsFound)
{
    NvsBindingStore store{ESP_OK, log};
    store.markBound();
    nvs.readErrors = {ESP_ERR_NVS_INVALID_HANDLE};
    EXPECT_TRUE(store.isBound());
}

// Three failed attempts: "not bound", with the error in the log. A missed
// lost snapshot is preferred to a false urgent one.
TEST_F(NvsStores, BindingThatCannotBeReadIsNotBound)
{
    NvsBindingStore store{ESP_OK, log};
    store.markBound();
    nvs.readErrors = {ESP_ERR_NVS_INVALID_HANDLE, ESP_ERR_NVS_INVALID_HANDLE, ESP_ERR_NVS_INVALID_HANDLE};
    EXPECT_FALSE(store.isBound());
    EXPECT_EQ(logLines("binding: read failed"), 1);
}

// A failed write is logged; the next start reads "not bound" again.
TEST_F(NvsStores, BindingWriteThatFailsIsLoggedAndNotKept)
{
    NvsBindingStore store{ESP_OK, log};
    nvs.writeError = ESP_ERR_NVS_NOT_ENOUGH_SPACE;
    store.markBound();
    EXPECT_EQ(logLines("binding: write failed"), 1);
    nvs.writeError = ESP_OK;
    EXPECT_FALSE(store.isBound());
}

// ---- The numbers' store ----

namespace {

TEST_F(NvsStores, NumbersAreAbsentOnACleanChip)
{
    NvsNumberStore store(ESP_OK, log);
    uint32_t       value = 7;
    EXPECT_EQ(store.load(NumberKind::SeqIssuedUpTo, value), LoadOutcome::Absent);
    EXPECT_EQ(value, 7u);
}

TEST_F(NvsStores, NumbersRoundTripUnderTheirOwnKeys)
{
    NvsNumberStore store(ESP_OK, log);
    EXPECT_TRUE(store.save(NumberKind::SeqIssuedUpTo, 32));
    EXPECT_TRUE(store.save(NumberKind::BatchIdIssuedUpTo, 16));
    EXPECT_TRUE(store.save(NumberKind::BootEpoch, 3));
    EXPECT_EQ(nvs.records.count("seq_upto"), 1u);
    EXPECT_EQ(nvs.records.count("batch_upto"), 1u);
    EXPECT_EQ(nvs.records.count("boot_epoch"), 1u);
    uint32_t value = 0;
    EXPECT_EQ(store.load(NumberKind::BatchIdIssuedUpTo, value), LoadOutcome::Found);
    EXPECT_EQ(value, 16u);
}

TEST_F(NvsStores, ANumberStoreThatDidNotOpenFails)
{
    NvsNumberStore store(ESP_FAIL, log);
    uint32_t       value = 0;
    EXPECT_EQ(store.load(NumberKind::BootEpoch, value), LoadOutcome::Failed);
    EXPECT_FALSE(store.save(NumberKind::BootEpoch, 1));
}

TEST_F(NvsStores, ANumberWriteThatFailsIsReported)
{
    nvs.writeError = ESP_FAIL;
    NvsNumberStore store(ESP_OK, log);
    EXPECT_FALSE(store.save(NumberKind::SeqIssuedUpTo, 16));
    EXPECT_EQ(logLines("seq_upto: write failed"), 1);
}

} // namespace
