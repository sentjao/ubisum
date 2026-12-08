// The numbers that never repeat and the start counter: blocks reserved in the
// store before their first number, the rest of a block skipped after a chip
// reset and kept through a deep sleep; the epoch counted at a chip reset only.
#include "core/ResetReason.h"
#include "core/numbers/BootEpoch.h"
#include "core/numbers/BootEpochState.h"
#include "core/numbers/INumberStore.h"
#include "core/numbers/NumberBlock.h"
#include "core/numbers/NumberBlockState.h"
#include "services/FakeLog.h"
#include <gtest/gtest.h>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

class FakeNumberStore : public INumberStore {
public:
    LoadOutcome load(NumberKind kind, uint32_t& value) override
    {
        ++loads;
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
        saves.push_back(value);
        if (failSaves)
            return false;
        values[kind] = value;
        return true;
    }

    std::map<NumberKind, uint32_t> values;
    std::vector<uint32_t>          saves;
    bool                           failLoads = false;
    bool                           failSaves = false;
    int                            loads     = 0;
};

constexpr uint32_t kBlock = 16;

struct Numbers {
    FakeNumberStore  store;
    NumberBlockState state;
    FakeLog          log;

    // A start: the state survives a deep sleep, a chip reset clears it.
    NumberBlock startAfter(bool chipReset)
    {
        if (chipReset)
        {
            state = NumberBlockState{};
        }
        NumberBlock block(NumberKind::SeqIssuedUpTo, kBlock, store, state, log);
        block.start();
        return block;
    }
};

TEST(NumberBlock, ACleanChipStartsAtOneAndReservesABlockFirst)
{
    Numbers n;
    NumberBlock block = n.startAfter(true);
    EXPECT_EQ(block.take(), 1u);
    ASSERT_EQ(n.store.saves.size(), 1u);
    EXPECT_EQ(n.store.saves[0], kBlock);
    for (uint32_t expected = 2; expected <= kBlock; ++expected)
    {
        EXPECT_EQ(block.take(), expected);
    }
    EXPECT_EQ(n.store.saves.size(), 1u);
    EXPECT_EQ(block.take(), kBlock + 1);
    ASSERT_EQ(n.store.saves.size(), 2u);
    EXPECT_EQ(n.store.saves[1], 2 * kBlock);
}

TEST(NumberBlock, AChipResetSkipsTheRestOfTheBlock)
{
    Numbers n;
    NumberBlock first = n.startAfter(true);
    first.take();
    first.take();   // 2 issued, up to 16 reserved.
    NumberBlock again = n.startAfter(true);
    EXPECT_EQ(again.take(), kBlock + 1);
    EXPECT_EQ(n.store.values[NumberKind::SeqIssuedUpTo], 2 * kBlock);
}

TEST(NumberBlock, ADeepSleepGoesOnWhereItStood)
{
    Numbers n;
    NumberBlock first = n.startAfter(true);
    first.take();
    first.take();
    const int loads = n.store.loads;
    NumberBlock woken = n.startAfter(false);
    EXPECT_EQ(woken.take(), 3u);
    EXPECT_EQ(n.store.loads, loads);
    EXPECT_EQ(n.store.saves.size(), 1u);
}

TEST(NumberBlock, AnUnreadableStoreIssuesNothing)
{
    Numbers n;
    n.store.failLoads = true;
    NumberBlock block = n.startAfter(true);
    EXPECT_FALSE(block.isAvailable());
    EXPECT_FALSE(block.take());
    EXPECT_TRUE(n.store.saves.empty());
}

TEST(NumberBlock, AFailedReservationStillIssuesAndSaysSo)
{
    Numbers n;
    n.store.failSaves = true;
    NumberBlock block = n.startAfter(true);
    EXPECT_EQ(block.take(), 1u);
    EXPECT_EQ(block.take(), 2u);
    EXPECT_EQ(n.store.saves.size(), 1u);   // Not tried again inside the block.
    ASSERT_FALSE(n.log.lines.empty());
    EXPECT_NE(n.log.lines.back().find("not saved"), std::string::npos);
}

TEST(NumberBlock, StartingTwiceReadsOnce)
{
    Numbers n;
    NumberBlock block = n.startAfter(true);
    block.start();
    EXPECT_EQ(n.store.loads, 1);
}

struct Epochs {
    FakeNumberStore store;
    BootEpochState  state;
    FakeLog         log;

    std::optional<uint32_t> startAfter(ResetReason reason)
    {
        if (isChipReset(reason))
        {
            state = BootEpochState{};
        }
        BootEpoch epoch(store, state, log);
        epoch.start(reason);
        return epoch.value();
    }
};

TEST(BootEpoch, TheFirstStartIsEpochOneAndIsWrittenAtOnce)
{
    Epochs e;
    EXPECT_EQ(e.startAfter(ResetReason::PowerOn), 1u);
    EXPECT_EQ(e.store.values[NumberKind::BootEpoch], 1u);
}

TEST(BootEpoch, EveryChipResetCounts)
{
    Epochs e;
    for (const ResetReason reason : {ResetReason::PowerOn, ResetReason::Brownout, ResetReason::Panic,
                                     ResetReason::Watchdog, ResetReason::Software, ResetReason::OtaReboot,
                                     ResetReason::Other})
    {
        e.startAfter(reason);
    }
    EXPECT_EQ(e.store.values[NumberKind::BootEpoch], 7u);
}

TEST(BootEpoch, AWakeDoesNotCount)
{
    Epochs e;
    e.startAfter(ResetReason::PowerOn);
    EXPECT_EQ(e.startAfter(ResetReason::DeepSleepWake), 1u);
    EXPECT_EQ(e.startAfter(ResetReason::ForcedSleep), 1u);
    EXPECT_EQ(e.store.saves.size(), 1u);
}

TEST(BootEpoch, AnUnreadableStoreLeavesTheEpochUnknown)
{
    Epochs e;
    e.store.values[NumberKind::BootEpoch] = 5;
    e.store.failLoads = true;
    EXPECT_FALSE(e.startAfter(ResetReason::Panic));
    EXPECT_TRUE(e.store.saves.empty());
}

TEST(BootEpoch, AFailedWriteStillUsesTheNewValue)
{
    Epochs e;
    e.store.values[NumberKind::BootEpoch] = 5;
    e.store.failSaves = true;
    EXPECT_EQ(e.startAfter(ResetReason::Software), 6u);
    ASSERT_FALSE(e.log.lines.empty());
    EXPECT_NE(e.log.lines.back().find("not saved"), std::string::npos);
}

} // namespace
