// The session's batches, built on the loop: the hand-over's states, the
// outbox's items in send order with their numbers, the fault-report marker's
// content, and the cases with nothing to send. Over the real F1 outbox.
#include "SampleFiles.h"
#include "TestKeys.h"
#include "commands/FakeCommandIntake.h"
#include "core/IUtcClock.h"
#include "core/numbers/BootEpoch.h"
#include "core/numbers/BootEpochState.h"
#include "core/numbers/INumberStore.h"
#include "core/numbers/NumberBlock.h"
#include "core/numbers/NumberBlockState.h"
#include "core/outbox/F1Outbox.h"
#include "core/outbox/OutboxRecordData.h"
#include "loop/FakeWakeSignal.h"
#include "protocol/session/BatchDesk.h"
#include "services/FakeClock.h"
#include "services/FakeFaultBacklog.h"
#include "services/FakeLog.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <optional>
#include <vector>

using namespace ubisum;
using namespace ubisum::session;
using namespace ubisum::tests;

namespace {

class MemoryNumberStore : public INumberStore {
public:
    LoadOutcome load(NumberKind kind, uint32_t& value) override
    {
        if (kind == unreadable)
            return LoadOutcome::Failed;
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
    std::optional<NumberKind>      unreadable;
};

class FixedUtcClock : public IUtcClock {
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

class BatchDeskTest : public ::testing::Test {
protected:
    BatchDeskTest()
    {
        std::memset(static_cast<void*>(&record_), 0, sizeof record_);   // Raw RTC memory.
        epoch_.start(ResetReason::PowerOn);
        seqs_.start();
        batchIds_.start();
        outbox_.start();
        image_.model     = "UB-BIKE-1";
        image_.hwRev     = "lilygo-t-sim7080g";
        image_.fwVersion = "0.1.0";
    }

    ItemSeq queue(OutboxItem i)
    {
        i.seq = outbox_.takeSeq();
        outbox_.enqueue(i);
        return i.seq;
    }

    std::optional<BuiltBatch> buildOnce(BatchDesk& desk)
    {
        EXPECT_TRUE(desk.request());
        desk.step(intake_);
        EXPECT_TRUE(desk.isAnswered());
        const auto answer = desk.take();
        return answer ? answer->batch : std::nullopt;
    }

    std::optional<BuiltBatch> buildOnce() { return buildOnce(desk_); }

    PsaCrypto                psa_;
    MemoryNumberStore        store_;
    NumberBlockState         seqState_;
    NumberBlockState         batchIdState_;
    BootEpochState           epochState_;
    fakes::FakeLog           log_;
    fakes::FakeClock         clock_;
    FixedUtcClock            utc_;
    BootEpoch                epoch_{store_, epochState_, log_};
    NumberBlock              seqs_{NumberKind::SeqIssuedUpTo, 16, store_, seqState_, log_};
    NumberBlock              batchIds_{NumberKind::BatchIdIssuedUpTo, 16, store_, batchIdState_, log_};
    OutboxRecordData         record_;
    F1Outbox                 outbox_{record_, seqs_, epoch_, clock_, utc_, log_};
    fakes::FakeFaultBacklog  faults_;
    reply::ReplyFaultState   replyFaultState_;
    reply::ReplyFaultCounter replyFaults_{replyFaultState_};
    TestSigner               signer_{privateScalarFromPem("keys/test-device.private.pem")};
    fakes::FakeWakeSignal    wake_;
    fakes::FakeCommandIntake intake_;
    batch::DeviceIdentity    image_;
    const Bytes              kidBytes_ = kidFromText(readSampleText("keys/test-device.kid"));
    envelope::Kid            kid_ = [this] {
        envelope::Kid kid{};
        std::copy(kidBytes_.begin(), kidBytes_.end(), kid.begin());
        return kid;
    }();
    BatchDeskDeps deps_{outbox_, faults_, batchIds_, epoch_, clock_, utc_, replyFaults_, signer_, wake_, log_};
    BatchDesk     desk_{deps_, kid_, image_};
};

} // namespace

// An empty outbox: answered, no batch, no batch number spent.
TEST_F(BatchDeskTest, AnEmptyOutboxBuildsNothing) {
    EXPECT_FALSE(buildOnce());
    EXPECT_EQ(batchIds_.take(), 1u);
}

// The items in send order -- HELLO before HEARTBEAT -- and the batch's numbers.
TEST_F(BatchDeskTest, TheItemsInSendOrder) {
    const ItemSeq heartbeat = queue(item(MessageType::Heartbeat));
    const ItemSeq hello     = queue(item(MessageType::Hello));
    const auto batch = buildOnce();
    ASSERT_TRUE(batch);
    EXPECT_EQ(std::vector<ItemSeq>(batch->seqs.begin(), batch->seqs.end()), (std::vector<ItemSeq>{hello, heartbeat}));
    EXPECT_EQ(batch->sent.batchId, 1u);
    EXPECT_EQ(batch->sent.deviceId, kid_);
    EXPECT_GT(batch->message.size(), 0u);
    EXPECT_EQ(batch->message[0], 0xD2);  // COSE_Sign1's tag 18.

    const auto next = buildOnce();
    ASSERT_TRUE(next);
    EXPECT_EQ(next->sent.batchId, 2u);   // A new number for every batch.
}

// The hand-over: asked once, built only with the processor idle, taken once.
TEST_F(BatchDeskTest, TheHandOver) {
    queue(item(MessageType::Heartbeat));
    EXPECT_FALSE(desk_.take());
    ASSERT_TRUE(desk_.request());
    EXPECT_EQ(wake_.ringCount, 1);
    EXPECT_FALSE(desk_.request());

    intake_.idle = false;
    desk_.step(intake_);
    EXPECT_FALSE(desk_.isAnswered());
    intake_.idle = true;
    desk_.step(intake_);
    EXPECT_TRUE(desk_.isAnswered());
    EXPECT_FALSE(desk_.request());
    EXPECT_TRUE(desk_.take());
    EXPECT_FALSE(desk_.take());
    EXPECT_TRUE(desk_.request());
}

// FC1-1: a request abandoned before the loop answered: the loop's next pass
// builds nothing and frees the desk; no batch number spent.
TEST_F(BatchDeskTest, ARequestAbandonedBeforeTheAnswer) {
    queue(item(MessageType::Heartbeat));
    ASSERT_TRUE(desk_.request());
    desk_.abandon();
    EXPECT_FALSE(desk_.isFree());
    EXPECT_FALSE(desk_.request());
    desk_.step(intake_);
    EXPECT_TRUE(desk_.isFree());
    EXPECT_FALSE(desk_.isAnswered());
    EXPECT_EQ(batchIds_.take(), 1u);
}

// FC1-1: an answer abandoned untaken is dropped; the desk is free at once.
TEST_F(BatchDeskTest, AnAnswerAbandonedUntaken) {
    queue(item(MessageType::Heartbeat));
    ASSERT_TRUE(desk_.request());
    desk_.step(intake_);
    ASSERT_TRUE(desk_.isAnswered());
    desk_.abandon();
    EXPECT_TRUE(desk_.isFree());
    EXPECT_FALSE(desk_.take());
    EXPECT_TRUE(buildOnce());   // The items stayed: the next batch has them.
}

// The marker: its content frozen once, and its new number in the batch.
TEST_F(BatchDeskTest, TheMarker) {
    const ItemSeq takenByTheMachine = queue(item(MessageType::FaultReport));
    faults_.snapshot.recordId       = 7;
    faults_.snapshot.accumulatorsId = 9;
    const auto batch = buildOnce();
    ASSERT_TRUE(batch);
    EXPECT_EQ(faults_.freezes, 1);
    ASSERT_EQ(batch->seqs.size(), 1u);
    EXPECT_NE(batch->seqs[0], takenByTheMachine);
}

// A marker with nothing to report is passed over: alone, it makes no batch.
TEST_F(BatchDeskTest, AnEmptyMarkerIsPassedOver) {
    queue(item(MessageType::FaultReport));
    EXPECT_FALSE(buildOnce());

    const ItemSeq heartbeat = queue(item(MessageType::Heartbeat));
    const auto batch = buildOnce();
    ASSERT_TRUE(batch);
    EXPECT_EQ(std::vector<ItemSeq>(batch->seqs.begin(), batch->seqs.end()), (std::vector<ItemSeq>{heartbeat}));
}

// FC1-2, K-118: boot_epoch unreadable at a chip reset, the other numbers
// healthy - no batch, and no batch number or marker number spent.
TEST_F(BatchDeskTest, NoBootEpochNoBatch) {
    queue(item(MessageType::Hello));
    const ItemSeq marker = queue(item(MessageType::FaultReport));
    store_.unreadable = NumberKind::BootEpoch;
    epoch_.start(ResetReason::Panic);
    ASSERT_FALSE(epoch_.value());
    EXPECT_FALSE(buildOnce());
    EXPECT_FALSE(log_.lines.empty());
    EXPECT_EQ(batchIds_.take(), 1u);
    EXPECT_EQ(seqs_.take(), marker + 1);   // The marker not renumbered.
}

// No identity: nothing is built, logged.
TEST_F(BatchDeskTest, NoIdentityNoBatch) {
    queue(item(MessageType::Heartbeat));
    BatchDesk desk{deps_, std::nullopt, image_};
    EXPECT_FALSE(buildOnce(desk));
    EXPECT_FALSE(log_.lines.empty());
}
