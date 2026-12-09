// The reply's hand-over between the session and the loop: the buffer's
// owner at each step, the processor's hold, and the outcome taken once.
// Every reply is signed for real by the test cloud key.
#include "CoseBuilder.h"
#include "ProtoBytes.h"
#include "SampleFiles.h"
#include "TestKeys.h"
#include "commands/FakeCommandIntake.h"
#include "core/UtcClock.h"
#include "core/UtcClockState.h"
#include "core/outbox/IOutboxQueue.h"
#include "core/outbox/OutboxEntry.h"
#include "loop/FakeWakeSignal.h"
#include "protocol/reply/ReplyDelivery.h"
#include "services/FakeClock.h"
#include "services/FakeFaultBacklog.h"
#include "services/FakeLog.h"
#include <psa/crypto.h>
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <vector>

using namespace ubisum;
using namespace ubisum::reply;
using namespace ubisum::tests;

namespace {

constexpr uint32_t kV         = 1;
constexpr uint32_t kDeviceId  = 2;
constexpr uint32_t kDigest    = 3;
constexpr uint32_t kAckBatch  = 4;
constexpr uint32_t kServerTime = 7;
constexpr uint32_t kBatchId   = 17;
constexpr int64_t  kTime      = 1794562202;

class RecordingOutbox : public IOutboxQueue {
public:
    size_t sendOrder(std::span<uint8_t>) const override { return 0; }
    const OutboxEntry& entry(size_t) const override { return entry_; }
    ItemSeq renumberMarker() override { return 0; }
    void acknowledge(std::span<const ItemSeq> seqs) override
    {
        ++acks;
        acknowledged.assign(seqs.begin(), seqs.end());
    }
    bool hasHighPriority() const override { return false; }
    int                  acks = 0;
    std::vector<ItemSeq> acknowledged;

private:
    OutboxEntry entry_{};
};

class ReplyDeliveryTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        ASSERT_EQ(keys_.add(cloudKid_, publicPointFromDer("keys/test-cloud.public.der")), PSA_SUCCESS);
        ASSERT_EQ(cloud_.status(), PSA_SUCCESS);
        std::copy(deviceKid_.begin(), deviceKid_.end(), sent_.deviceId.begin());
        sent_.batchId = kBatchId;
        std::copy(digest_.begin(), digest_.end(), sent_.digest.bytes.begin());
    }

    Bytes acknowledgement(uint32_t batchId = kBatchId) const
    {
        return concat({uintField(kV, 1), lenField(kDeviceId, deviceKid_), lenField(kDigest, digest_),
                       uintField(kAckBatch, batchId), intField(kServerTime, kTime)});
    }

    // Signs the payload as the cloud does and fills the receive buffer, as the
    // session's transport would.
    size_t receive(const Bytes& payload)
    {
        CoseParts parts;
        parts.protectedMap = canonicalProtected(cloudKid_);
        parts.payload      = payload;
        const Bytes message = buildMessage(parts, cloud_.id());
        std::copy(message.begin(), message.end(), delivery_.receiveBuffer().begin());
        return message.size();
    }

    void step() { delivery_.step(0, intake_); }

    PsaCrypto         psa_;
    const Bytes       cloudKid_  = kidFromText(readSampleText("keys/test-cloud.kid"));
    const Bytes       deviceKid_ = kidFromText(readSampleText("keys/test-device.kid"));
    const Bytes       digest_    = jsonHex(readSampleText("vectors/batch-envelope.json"), "batch_digest");
    TestCloudKeyStore keys_;
    VolatileKey       cloud_ = VolatileKey::privateKey(privateScalarFromPem("keys/test-cloud.private.pem"), PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256));
    SentBatch         sent_;
    const std::array<ItemSeq, 2> seqs_{4, 5};

    fakes::FakeClock         monotonic_;
    UtcClockState            utcState_;
    UtcClock                 utc_{monotonic_, utcState_};
    RecordingOutbox          outbox_;
    fakes::FakeFaultBacklog  faults_;
    ReplyFaultState          counterState_;
    ReplyFaultCounter        counter_{counterState_};
    fakes::FakeLog           log_;
    fakes::FakeWakeSignal    wake_;
    fakes::FakeCommandIntake intake_;
    ReplyReader              reader_{keys_};
    ReplyApplier             applier_{utc_, outbox_, faults_, counter_, log_};
    ReplyDelivery            delivery_{reader_, applier_, wake_};
};

} // namespace

// Nothing posted: a pass does nothing.
TEST_F(ReplyDeliveryTest, NothingPosted) {
    step();
    EXPECT_TRUE(delivery_.isFree());
    EXPECT_FALSE(delivery_.takeOutcome());
    EXPECT_EQ(intake_.begins, 0);
}

// The whole way: posted, applied once, the outcome taken once, the buffer
// free again once the processor is idle.
TEST_F(ReplyDeliveryTest, TheWholeWay) {
    ASSERT_TRUE(delivery_.post(receive(acknowledgement()), sent_, seqs_));
    EXPECT_FALSE(delivery_.isFree());
    EXPECT_EQ(wake_.ringCount, 1);
    EXPECT_FALSE(delivery_.takeOutcome());

    step();
    EXPECT_EQ(outbox_.acknowledged, (std::vector<ItemSeq>{4, 5}));
    EXPECT_EQ(utc_.now()->unixS, kTime);
    EXPECT_EQ(intake_.begins, 1);
    step();
    EXPECT_EQ(outbox_.acks, 1);
    EXPECT_FALSE(delivery_.isFree());

    intake_.idle = false;  // The processor holds the reply's commands.
    EXPECT_EQ(delivery_.takeOutcome(), ReplyOutcome::Acknowledged);
    EXPECT_FALSE(delivery_.takeOutcome());
    EXPECT_EQ(wake_.ringCount, 2);
    step();
    EXPECT_FALSE(delivery_.isFree());

    intake_.idle = true;
    step();
    EXPECT_TRUE(delivery_.isFree());
    EXPECT_EQ(outbox_.acks, 1);
}

// A busy processor: the reply waits, posted.
TEST_F(ReplyDeliveryTest, ABusyProcessorDelaysTheReply) {
    intake_.idle = false;
    ASSERT_TRUE(delivery_.post(receive(acknowledgement()), sent_, seqs_));
    step();
    EXPECT_EQ(outbox_.acks, 0);
    EXPECT_FALSE(delivery_.takeOutcome());
    intake_.idle = true;
    step();
    EXPECT_EQ(delivery_.takeOutcome(), ReplyOutcome::Acknowledged);
}

// FC1-1: a reply abandoned before the loop applied it is dropped unread -
// nothing acknowledged, the buffer free at the next pass.
TEST_F(ReplyDeliveryTest, AnAbandonedReplyIsDropped) {
    intake_.idle = false;
    ASSERT_TRUE(delivery_.post(receive(acknowledgement()), sent_, seqs_));
    step();
    delivery_.abandon();
    EXPECT_FALSE(delivery_.isFree());
    intake_.idle = true;
    step();
    EXPECT_TRUE(delivery_.isFree());
    EXPECT_EQ(outbox_.acks, 0);
    EXPECT_FALSE(delivery_.takeOutcome());
}

// FC1-1: a reply abandoned after it was applied settles as if taken: free once
// the processor is idle; what it acknowledged stays acknowledged.
TEST_F(ReplyDeliveryTest, AnAppliedReplyAbandonedSettles) {
    ASSERT_TRUE(delivery_.post(receive(acknowledgement()), sent_, seqs_));
    step();
    EXPECT_EQ(outbox_.acks, 1);
    intake_.idle = false;
    delivery_.abandon();
    step();
    EXPECT_FALSE(delivery_.isFree());
    intake_.idle = true;
    step();
    EXPECT_TRUE(delivery_.isFree());
    EXPECT_FALSE(delivery_.takeOutcome());
}

// Abandoning with nothing posted changes nothing.
TEST_F(ReplyDeliveryTest, AbandonWithNothingPosted) {
    delivery_.abandon();
    EXPECT_TRUE(delivery_.isFree());
}

// The buffer is the session's only while free; a length above it is refused.
TEST_F(ReplyDeliveryTest, PostOnlyWhenFree) {
    EXPECT_FALSE(delivery_.post(delivery_.receiveBuffer().size() + 1, sent_, seqs_));
    EXPECT_TRUE(delivery_.isFree());
    ASSERT_TRUE(delivery_.post(receive(acknowledgement()), sent_, seqs_));
    EXPECT_FALSE(delivery_.post(1, sent_, seqs_));
    step();
    EXPECT_FALSE(delivery_.post(1, sent_, seqs_));
    EXPECT_EQ(delivery_.takeOutcome(), ReplyOutcome::Acknowledged);
    EXPECT_FALSE(delivery_.post(1, sent_, seqs_));
    step();
    EXPECT_TRUE(delivery_.post(1, sent_, seqs_));
}

// A signed reply about another batch: class 2, nothing deleted.
TEST_F(ReplyDeliveryTest, AnotherBatchIsClassTwo) {
    ASSERT_TRUE(delivery_.post(receive(acknowledgement(kBatchId + 1)), sent_, seqs_));
    step();
    EXPECT_EQ(delivery_.takeOutcome(), ReplyOutcome::NotThisBatch);
    EXPECT_EQ(outbox_.acks, 0);
    EXPECT_EQ(intake_.begins, 0);
    EXPECT_EQ(counter_.count(), 1u);
}

// Bytes that are no signed message: class 1.
TEST_F(ReplyDeliveryTest, GarbageIsClassOne) {
    std::fill_n(delivery_.receiveBuffer().begin(), 8, uint8_t{0xA5});
    ASSERT_TRUE(delivery_.post(8, sent_, seqs_));
    step();
    EXPECT_EQ(delivery_.takeOutcome(), ReplyOutcome::Unverified);
    EXPECT_EQ(counter_.count(), 0u);
    EXPECT_FALSE(utc_.now());
}
