// The F1 outbox: the record checked at the start, the items numbered and
// stamped, the send order, the HELLO rules, the one marker and its new number
// at every build, the acknowledgement by number, and eviction when full.
#include "core/IUtcClock.h"
#include "core/numbers/BootEpoch.h"
#include "core/numbers/BootEpochState.h"
#include "core/numbers/INumberStore.h"
#include "core/numbers/NumberBlock.h"
#include "core/numbers/NumberBlockState.h"
#include "core/outbox/F1Outbox.h"
#include "core/outbox/OutboxRecordData.h"
#include "core/loop/IServiceTimers.h"
#include "services/FakeClock.h"
#include "services/FakeLog.h"
#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <algorithm>
#include <cstring>
#include <map>
#include <optional>
#include <utility>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

class MemoryNumberStore : public INumberStore {
public:
    LoadOutcome load(NumberKind kind, uint32_t& value) override
    {
        const auto it = values.find(kind);
        if (it == values.end())
            return LoadOutcome::Absent;
        value = it->second;
        return LoadOutcome::Found;
    }
    bool save(NumberKind kind, uint32_t value) override
    {
        values[kind] = value;
        return true;
    }
    std::map<NumberKind, uint32_t> values;
};

class FakeUtcClock : public IUtcClock {
public:
    void setFromServer(int64_t unixS) override { time = UtcTime{unixS, 0}; }
    std::optional<UtcTime> now() const override { return time; }
    std::optional<UtcTime> time;
};

OutboxItem item(MessageType type)
{
    OutboxItem i;
    i.type = type;
    return i;
}

OutboxItem hello(HelloReason reason)
{
    OutboxItem i = item(MessageType::Hello);
    i.helloReason = reason;
    return i;
}

// The record in "RTC memory": it outlives the outbox object, as on the board.
struct Fix {
    Fix()
    {
        std::memset(&record, 0xA5, sizeof record);   // Garbage, as after a power loss.
        epoch.start(ResetReason::PowerOn);
        seqs.start();
        outbox.start();
    }

    // Takes the number and queues, as the machine does.
    ItemSeq queue(OutboxItem i)
    {
        i.seq = outbox.takeSeq();
        outbox.enqueue(i);
        return i.seq;
    }

    std::vector<MessageType> typesInSendOrder()
    {
        std::array<uint8_t, kOutboxCapacity> order = {};
        const size_t n = outbox.sendOrder(order);
        std::vector<MessageType> types;
        for (size_t k = 0; k < n; ++k)
        {
            types.push_back(outbox.entry(order[k]).item.type);
        }
        return types;
    }

    std::vector<ItemSeq> seqsInSendOrder()
    {
        std::array<uint8_t, kOutboxCapacity> order = {};
        const size_t n = outbox.sendOrder(order);
        std::vector<ItemSeq> numbers;
        for (size_t k = 0; k < n; ++k)
        {
            numbers.push_back(outbox.entry(order[k]).item.seq);
        }
        return numbers;
    }

    MemoryNumberStore store;
    NumberBlockState  seqState;
    BootEpochState    epochState;
    FakeLog           log;
    FakeClock         clock;
    FakeUtcClock      utc;
    BootEpoch         epoch{store, epochState, log};
    NumberBlock       seqs{NumberKind::SeqIssuedUpTo, 16, store, seqState, log};
    OutboxRecordData  record;
    F1Outbox          outbox{record, seqs, epoch, clock, utc, log};
};

TEST(F1Outbox, GarbageAtTheStartIsAnEmptyOutbox)
{
    Fix f;
    EXPECT_TRUE(f.outbox.isEmpty());
    EXPECT_EQ(f.record.magic, kOutboxRecordMagic);
}

TEST(F1Outbox, AValidRecordSurvivesARestart)
{
    Fix f;
    f.queue(item(MessageType::Heartbeat));
    F1Outbox again{f.record, f.seqs, f.epoch, f.clock, f.utc, f.log};
    again.start();
    EXPECT_FALSE(again.isEmpty());
    EXPECT_EQ(again.entry(0).item.seq, 1u);
}

TEST(F1Outbox, ATornRecordIsEmpty)
{
    Fix f;
    f.queue(item(MessageType::Heartbeat));
    f.record.entries[0].item.seq ^= 1;   // A write cut by a reset.
    F1Outbox again{f.record, f.seqs, f.epoch, f.clock, f.utc, f.log};
    again.start();
    EXPECT_TRUE(again.isEmpty());
}

TEST(F1Outbox, ACountAboveTheCapacityIsEmpty)
{
    Fix f;
    f.record.count = kOutboxCapacity + 1;
    F1Outbox again{f.record, f.seqs, f.epoch, f.clock, f.utc, f.log};
    again.start();
    EXPECT_TRUE(again.isEmpty());
}

TEST(F1Outbox, AnItemIsStampedWithItsCreation)
{
    Fix f;
    f.clock.now = 5'000'000;
    f.queue(item(MessageType::Heartbeat));
    f.utc.time = UtcTime{1'800'000'000, 7};
    f.clock.now = 6'000'000;
    f.queue(item(MessageType::Heartbeat));
    const OutboxEntry& first  = f.outbox.entry(0);
    const OutboxEntry& second = f.outbox.entry(1);
    EXPECT_EQ(first.createdEpoch, 1u);
    EXPECT_EQ(first.createdUs, 5'000'000u);
    EXPECT_FALSE(first.hasUtc);
    EXPECT_TRUE(second.hasUtc);
    EXPECT_EQ(second.createdUnixS, 1'800'000'000);
    EXPECT_EQ(second.syncAgeS, 7u);
}

TEST(F1Outbox, HighBeforeLowInCreationOrder)
{
    Fix f;
    f.queue(item(MessageType::Heartbeat));      // 1
    f.queue(hello(HelloReason::Reset));         // 2
    f.queue(item(MessageType::Heartbeat));      // 3
    f.queue(item(MessageType::FaultReport));    // 4
    EXPECT_EQ(f.seqsInSendOrder(), (std::vector<ItemSeq>{2, 4, 1, 3}));
}

TEST(F1Outbox, AnItemWithoutANumberIsNotQueued)
{
    Fix f;
    f.outbox.enqueue(item(MessageType::Heartbeat));
    EXPECT_TRUE(f.outbox.isEmpty());
}

TEST(F1Outbox, TheAcknowledgementDeletesExactlyTheNumbersGiven)
{
    Fix f;
    const ItemSeq a = f.queue(item(MessageType::Heartbeat));
    f.queue(hello(HelloReason::Reset));
    const ItemSeq c = f.queue(item(MessageType::Heartbeat));
    const std::array<ItemSeq, 3> acked{a, c, 99};
    f.outbox.acknowledge(acked);
    EXPECT_EQ(f.seqsInSendOrder(), (std::vector<ItemSeq>{2}));
}

// ---- HELLO ----

TEST(F1Outbox, ANewHelloReplacesTheUnsentOne)
{
    Fix f;
    f.queue(hello(HelloReason::Reset));         // 1
    f.queue(item(MessageType::Heartbeat));      // 2
    f.queue(hello(HelloReason::Reset));         // 3
    EXPECT_EQ(f.seqsInSendOrder(), (std::vector<ItemSeq>{3, 2}));
    EXPECT_EQ(f.outbox.replacedHellos(), 1u);
}

TEST(F1Outbox, ABindingHelloIsNeverReplacedAndNeverReplaces)
{
    Fix f;
    f.queue(hello(HelloReason::Reset));         // 1: before the binding
    f.queue(hello(HelloReason::Binding));       // 2
    f.queue(hello(HelloReason::Binding));       // 3
    EXPECT_EQ(f.seqsInSendOrder(), (std::vector<ItemSeq>{1, 2, 3}));
    EXPECT_EQ(f.outbox.replacedHellos(), 0u);
}

TEST(F1Outbox, OnlyTheSegmentAfterTheLastBindingIsTouched)
{
    Fix f;
    f.queue(hello(HelloReason::Reset));         // 1: before the binding, kept
    f.queue(hello(HelloReason::Binding));       // 2
    f.queue(hello(HelloReason::Reset));         // 3: inserted, nothing after the Binding
    f.queue(hello(HelloReason::Recovered));     // 4: replaces 3
    EXPECT_EQ(f.seqsInSendOrder(), (std::vector<ItemSeq>{1, 2, 4}));
    f.queue(hello(HelloReason::Binding));       // 5
    f.queue(hello(HelloReason::Reset));         // 6: after the last Binding, inserted
    EXPECT_EQ(f.seqsInSendOrder(), (std::vector<ItemSeq>{1, 2, 4, 5, 6}));
    EXPECT_EQ(f.outbox.replacedHellos(), 1u);
}

TEST(F1Outbox, AReplacingHelloEntersAtItsOwnCreation)
{
    Fix f;
    f.queue(hello(HelloReason::Reset));         // 1
    f.queue(item(MessageType::FaultReport));    // 2
    f.queue(hello(HelloReason::Reset));         // 3: replaces 1, after the marker
    EXPECT_EQ(f.seqsInSendOrder(), (std::vector<ItemSeq>{2, 3}));
}

// ---- The fault-report marker ----

TEST(F1Outbox, OneMarkerAtMost)
{
    Fix f;
    f.queue(item(MessageType::FaultReport));
    f.queue(item(MessageType::FaultReport));
    EXPECT_EQ(f.typesInSendOrder(), (std::vector<MessageType>{MessageType::FaultReport}));
}

TEST(F1Outbox, TheMarkerTakesANewNumberAtEveryBuild)
{
    Fix f;
    f.queue(item(MessageType::FaultReport));    // 1
    f.queue(item(MessageType::Heartbeat));      // 2
    const ItemSeq first = f.outbox.renumberMarker();
    EXPECT_EQ(first, 3u);
    const ItemSeq second = f.outbox.renumberMarker();   // The reply was lost: a new build.
    EXPECT_EQ(second, 4u);
    const std::array<ItemSeq, 1> stale{first};
    f.outbox.acknowledge(stale);
    EXPECT_EQ(f.typesInSendOrder().size(), 2u);   // The old number deletes nothing.
    const std::array<ItemSeq, 2> acked{second, 2};
    f.outbox.acknowledge(acked);
    EXPECT_TRUE(f.outbox.isEmpty());
}

TEST(F1Outbox, NoMarkerNoNumber)
{
    Fix f;
    f.queue(item(MessageType::Heartbeat));
    EXPECT_EQ(f.outbox.renumberMarker(), 0u);
}

// ---- Capacity ----

// The worst case: the protected four, then HEARTBEATs to full and one more.
TEST(F1Outbox, TheOldestHeartbeatIsEvictedWhenFull)
{
    Fix f;
    f.queue(hello(HelloReason::Reset));         // 1: before the binding
    f.queue(hello(HelloReason::Binding));       // 2
    f.queue(hello(HelloReason::Reset));         // 3: after it
    f.queue(item(MessageType::FaultReport));    // 4: the marker
    std::vector<ItemSeq> heartbeats;
    for (size_t i = 0; i < kOutboxCapacity - kOutboxProtectedMaximum; ++i)
    {
        heartbeats.push_back(f.queue(item(MessageType::Heartbeat)));
    }
    const ItemSeq extra = f.queue(item(MessageType::Heartbeat));
    EXPECT_EQ(f.outbox.evictedHeartbeats(), 1u);
    const std::vector<ItemSeq> seqs = f.seqsInSendOrder();
    ASSERT_EQ(seqs.size(), kOutboxCapacity);
    EXPECT_EQ(std::vector<ItemSeq>(seqs.begin(), seqs.begin() + 4), (std::vector<ItemSeq>{1, 2, 3, 4}));
    EXPECT_EQ(std::count(seqs.begin(), seqs.end(), heartbeats.front()), 0);
    EXPECT_EQ(seqs.back(), extra);
}

TEST(F1Outbox, FullWithNothingToEvictDropsTheNewItem)
{
    Fix f;
    for (size_t i = 0; i < kOutboxCapacity; ++i)
    {
        f.queue(hello(HelloReason::Binding));
    }
    f.queue(hello(HelloReason::Binding));
    EXPECT_EQ(f.seqsInSendOrder().size(), kOutboxCapacity);
    EXPECT_EQ(f.seqsInSendOrder().back(), kOutboxCapacity);
}

TEST(F1Outbox, SessionRequestsMerge)
{
    Fix f;
    EXPECT_FALSE(f.outbox.takeSessionRequest());
    f.outbox.requestSession();
    f.outbox.requestSession();
    EXPECT_TRUE(f.outbox.takeSessionRequest());
    EXPECT_FALSE(f.outbox.takeSessionRequest());
}

// C-25: a request arms the session's timer due now, so that its deadline keeps
// the device awake until the session's task has started its operation.
class ArmedTimers : public IServiceTimers {
public:
    void arm(ServiceTimer t, uint64_t delayUs) override { armed.push_back({t, delayUs}); }
    void cancel(ServiceTimer) override {}
    bool consume(ServiceTimer) override { return false; }
    std::vector<std::pair<ServiceTimer, uint64_t>> armed;
};

TEST(F1Outbox, ARequestArmsTheSessionTimerDueNow)
{
    Fix          f;
    ArmedTimers  timers;
    f.outbox.requestSession();   // Not bound yet: nothing to arm.
    f.outbox.bindSessionTimer(timers);
    f.outbox.requestSession();
    ASSERT_EQ(timers.armed.size(), 1u);
    EXPECT_EQ(timers.armed[0].first, ServiceTimer::SessionRetry);
    EXPECT_EQ(timers.armed[0].second, 0u);
}

} // namespace
