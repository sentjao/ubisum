// The numbers' copy in RAM that outlives resets: the larger of two valid
// copies, the copy written before the store, an unreadable store numbering on
// from the copy and reported once, a copy lost with the power.
#include "core/numbers/BootEpoch.h"
#include "core/numbers/BootEpochState.h"
#include "core/numbers/MirroredNumberStore.h"
#include "core/numbers/NumberBlock.h"
#include "core/numbers/NumberBlockState.h"
#include "loop/FakeFaultSink.h"
#include "services/FakeLog.h"
#include <gtest/gtest.h>
#include <cstdint>
#include <cstring>
#include <map>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

class FakeNumberStore : public INumberStore {
public:
    LoadOutcome load(NumberKind kind, uint32_t& value) override
    {
        if (failLoads)
            return LoadOutcome::Failed;
        const auto it = values.find(kind);
        if (it == values.end())
            return LoadOutcome::Absent;
        value = it->second;
        return LoadOutcome::Found;
    }
    bool save(NumberKind kind, uint32_t value) override
    {
        if (failSaves)
            return false;
        values[kind] = value;
        return true;
    }

    std::map<NumberKind, uint32_t> values;
    bool                           failLoads = false;
    bool                           failSaves = false;
};

constexpr uint32_t kBlock = 16;

struct Device {
    FakeNumberStore  nvs;
    NumberMirrorData mirror;  // Survives a reset; a power loss garbles it.
    FakeLog          log;
    FakeFaultSink    faults;
    NumberBlockState seqState;

    // A chip reset: the RTC_DATA state is cleared, the RTC_NOINIT copy kept.
    std::optional<uint32_t> firstSeqAfterReset()
    {
        seqState = NumberBlockState{};
        MirroredNumberStore store{nvs, mirror, log};
        store.start();
        NumberBlock seqs{NumberKind::SeqIssuedUpTo, kBlock, store, seqState, log};
        seqs.start();
        const std::optional<uint32_t> first = seqs.take();
        store.reportFailures(faults);
        return first;
    }

    void losePower() { std::memset(static_cast<void*>(&mirror), 0xA5, sizeof(mirror)); }
};

} // namespace

TEST(MirroredNumbers, BothCopiesFollowTheBlocks)
{
    Device d;
    EXPECT_EQ(d.firstSeqAfterReset(), 1u);
    EXPECT_EQ(d.nvs.values[NumberKind::SeqIssuedUpTo], kBlock);
    EXPECT_EQ(d.firstSeqAfterReset(), kBlock + 1);
    EXPECT_TRUE(d.faults.records.empty());
}

// A block whose NVS write failed: the copy has it, so a reset cannot repeat it.
TEST(MirroredNumbers, AFailedWriteIsCoveredByTheCopy)
{
    Device d;
    EXPECT_EQ(d.firstSeqAfterReset(), 1u);
    d.nvs.failSaves = true;
    EXPECT_EQ(d.firstSeqAfterReset(), kBlock + 1);
    EXPECT_EQ(d.nvs.values[NumberKind::SeqIssuedUpTo], kBlock) << "NVS behind";
    d.nvs.failSaves = false;
    EXPECT_EQ(d.firstSeqAfterReset(), 2 * kBlock + 1) << "the larger copy wins";
}

// An unreadable NVS record with a valid copy: numbering goes on, reported once.
TEST(MirroredNumbers, AnUnreadableStoreGoesOnFromTheCopy)
{
    Device d;
    EXPECT_EQ(d.firstSeqAfterReset(), 1u);
    d.nvs.failLoads = true;
    EXPECT_EQ(d.firstSeqAfterReset(), kBlock + 1);
    ASSERT_EQ(d.faults.records.size(), 1u);
    EXPECT_EQ(d.faults.records[0].kind, FaultKind::StorageReadFailed);
}

// No valid copy (a power loss) and an unreadable store: no number, reported.
TEST(MirroredNumbers, NoCopyAndAnUnreadableStoreIssueNothing)
{
    Device d;
    EXPECT_EQ(d.firstSeqAfterReset(), 1u);
    d.losePower();
    d.nvs.failLoads = true;
    EXPECT_EQ(d.firstSeqAfterReset(), std::nullopt);
    ASSERT_EQ(d.faults.records.size(), 1u);
    EXPECT_EQ(d.faults.records[0].kind, FaultKind::StorageReadFailed);
}

// After a power loss the copy is empty: NVS alone, as before the copy existed.
TEST(MirroredNumbers, APowerLossLeavesNvsAlone)
{
    Device d;
    EXPECT_EQ(d.firstSeqAfterReset(), 1u);
    d.losePower();
    EXPECT_EQ(d.firstSeqAfterReset(), kBlock + 1);
    EXPECT_TRUE(d.faults.records.empty());
}

// The start counter goes on from the copy too, and never goes back.
TEST(MirroredNumbers, TheStartCounterGoesOnFromTheCopy)
{
    Device d;
    MirroredNumberStore store{d.nvs, d.mirror, d.log};
    store.start();
    BootEpochState epochState;
    BootEpoch{store, epochState, d.log}.start(ResetReason::PowerOn);
    EXPECT_EQ(epochState.value, 1u);

    d.nvs.failLoads = true;
    epochState = BootEpochState{};
    BootEpoch epoch{store, epochState, d.log};
    epoch.start(ResetReason::Panic);
    EXPECT_EQ(epoch.value(), 2u);
    store.reportFailures(d.faults);
    ASSERT_EQ(d.faults.records.size(), 1u);
}
