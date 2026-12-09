// Applying a reply's verdict: the order (the clock, the acknowledgement,
// fault_ack, the commands), what each verdict applies, and the reply-fault
// counter. The verdicts are built by hand: reading them is ReplyReader's test.
#include "commands/FakeCommandIntake.h"
#include "core/IUtcClock.h"
#include "core/outbox/IOutboxQueue.h"
#include "core/outbox/OutboxEntry.h"
#include "protocol/reply/ReplyApplier.h"
#include "services/FakeFaultBacklog.h"
#include "services/FakeLog.h"
#include <gtest/gtest.h>
#include <array>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::reply;

namespace {

using Reason = ubisum_device_protocol_v1_ReplyFaultReason;
constexpr Reason kServerTimeInvalid = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_SERVER_TIME_INVALID;
constexpr Reason kFaultAckInvalid   = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_FAULT_ACK_INVALID;
constexpr Reason kCmdSeqMissing     = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_CMD_SEQ_MISSING;
constexpr Reason kDigestMismatch    = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_DIGEST_MISMATCH;
constexpr Reason kBrokenFrame       = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_BROKEN_FRAME;
constexpr int64_t kTime             = 1794562202;

using Journal = std::vector<std::string>;

class JournalClock : public IUtcClock {
public:
    explicit JournalClock(Journal& journal) : journal_(journal) {}
    void setFromServer(int64_t unixS) override
    {
        journal_.push_back("clock");
        set = unixS;
    }
    std::optional<UtcTime> now() const override { return std::nullopt; }
    std::optional<int64_t> set;

private:
    Journal& journal_;
};

class JournalOutbox : public IOutboxQueue {
public:
    explicit JournalOutbox(Journal& journal) : journal_(journal) {}
    size_t sendOrder(std::span<uint8_t>) const override { return 0; }
    const OutboxEntry& entry(size_t) const override { return entry_; }
    ItemSeq renumberMarker() override { return 0; }
    void acknowledge(std::span<const ItemSeq> seqs) override
    {
        journal_.push_back("acknowledge");
        acknowledged.assign(seqs.begin(), seqs.end());
    }
    bool hasHighPriority() const override { return false; }
    bool takeSessionRequest() override { return false; }
    std::vector<ItemSeq> acknowledged;

private:
    Journal&    journal_;
    OutboxEntry entry_{};
};

class JournalFaults : public fakes::FakeFaultBacklog {
public:
    explicit JournalFaults(Journal& journal) : journal_(journal) {}
    void markReported(uint32_t recordId, std::span<const uint32_t> faultIds) override
    {
        journal_.push_back("fault_ack");
        FakeFaultBacklog::markReported(recordId, faultIds);
    }

private:
    Journal& journal_;
};

class JournalIntake : public fakes::FakeCommandIntake {
public:
    explicit JournalIntake(Journal& journal) : journal_(journal) {}
    void begin(IReplyCommands& commands) override
    {
        journal_.push_back("begin");
        commandCount = commands.count();
        FakeCommandIntake::begin(commands);
    }
    uint8_t commandCount = 0xFF;

private:
    Journal& journal_;
};

class ReplyApplierTest : public ::testing::Test {
protected:
    ReplyApplierTest()
    {
        faultAck_.has_record_id   = true;
        faultAck_.record_id       = 7;
        faultAck_.fault_ids_count = 2;
        faultAck_.fault_ids[0]    = 9;
        faultAck_.fault_ids[1]    = 10;
    }

    SoundReply acknowledgement() const
    {
        SoundReply reply;
        reply.kind            = ReplyKind::Acknowledgement;
        reply.serverTimeUnixS = kTime;
        return reply;
    }

    SoundReply refusal() const
    {
        SoundReply reply = acknowledgement();
        reply.kind          = ReplyKind::Refusal;
        reply.refusalReason = ubisum_device_protocol_v1_BatchRefusalReason_BATCH_REFUSAL_REASON_UNKNOWN_DEVICE;
        return reply;
    }

    SoundReply withFaultAck(SoundReply reply) const
    {
        reply.faultAckState = FaultAckDecoder::State::Sound;
        reply.faultAck      = &faultAck_;
        return reply;
    }

    ReplyOutcome apply(const std::expected<SoundReply, RefusedReply>& verdict)
    {
        return applier_.apply(verdict, seqs_, intake_);
    }

    // A refused reply's verdict.
    static RefusedReply refused(ReplyClass replyClass, std::optional<Reason> reason)
    {
        RefusedReply reply;
        reply.replyClass = replyClass;
        reply.reason     = reason;
        if (replyClass == ReplyClass::Unverified)
        {
            reply.envelopeFault = envelope::EnvelopeFault::BadSignature;
        }
        return reply;
    }

    void expectNothingApplied()
    {
        EXPECT_FALSE(clock_.set);
        EXPECT_TRUE(outbox_.acknowledged.empty());
        EXPECT_EQ(faults_.acks, 0);
        EXPECT_EQ(intake_.begins, 0);
    }

    Journal                         journal_;
    JournalClock                    clock_{journal_};
    JournalOutbox                   outbox_{journal_};
    JournalFaults                   faults_{journal_};
    JournalIntake                   intake_{journal_};
    ReplyFaultState                 state_;
    ReplyFaultCounter               counter_{state_};
    fakes::FakeLog                  log_;
    ReplyApplier                    applier_{clock_, outbox_, faults_, counter_, log_};
    ubisum_device_protocol_v1_FaultAck faultAck_ = ubisum_device_protocol_v1_FaultAck_init_zero;
    const std::array<ItemSeq, 3>    seqs_{4, 5, 9};
};

} // namespace

// The order of a sound acknowledgement, and what each step was given.
TEST_F(ReplyApplierTest, AnAcknowledgementAppliesInOrder) {
    EXPECT_EQ(apply(withFaultAck(acknowledgement())), ReplyOutcome::Acknowledged);
    EXPECT_EQ(journal_, (Journal{"clock", "acknowledge", "fault_ack", "begin"}));
    EXPECT_EQ(clock_.set, kTime);
    EXPECT_EQ(outbox_.acknowledged, (std::vector<ItemSeq>{4, 5, 9}));
    EXPECT_EQ(faults_.ackedRecordId, 7u);
    EXPECT_EQ(faults_.ackedIds, (std::vector<uint32_t>{9, 10}));
    EXPECT_EQ(intake_.commandCount, 0u);
}

// No fault_ack: nothing handed to the fault record, the rest applies.
TEST_F(ReplyApplierTest, NoFaultAck) {
    EXPECT_EQ(apply(acknowledgement()), ReplyOutcome::Acknowledged);
    EXPECT_EQ(journal_, (Journal{"clock", "acknowledge", "begin"}));
}

// The commands' places reach the processor through begin().
TEST_F(ReplyApplierTest, TheCommandsGoToTheProcessor) {
    const std::array<CommandPlace, 2> places{CommandPlace{true, 41, 10, 0, 4}, CommandPlace{true, 43, 10, 4, 4}};
    const std::array<uint8_t, 8>      payload{};
    SoundReply reply = acknowledgement();
    reply.commands = places;
    reply.payload  = payload;
    EXPECT_EQ(apply(reply), ReplyOutcome::Acknowledged);
    EXPECT_EQ(intake_.commandCount, 2u);
    EXPECT_EQ(counter_.count(), 0u);
}

// A signed refusal sets the clock and nothing else.
TEST_F(ReplyApplierTest, ARefusalSetsTheClockOnly) {
    EXPECT_EQ(apply(withFaultAck(refusal())), ReplyOutcome::BatchRefused);
    EXPECT_EQ(journal_, (Journal{"clock"}));
    EXPECT_EQ(counter_.count(), 0u);
}

// Class 1: nothing applies, nothing counts.
TEST_F(ReplyApplierTest, ClassOneChangesNothing) {
    state_.count = 2;
    EXPECT_EQ(apply(std::unexpected(refused(ReplyClass::Unverified, std::nullopt))), ReplyOutcome::Unverified);
    expectNothingApplied();
    EXPECT_EQ(counter_.count(), 2u);
}

// Class 2 and 3: nothing applies; the reason counts.
TEST_F(ReplyApplierTest, ClassesTwoAndThreeCount) {
    EXPECT_EQ(apply(std::unexpected(refused(ReplyClass::NotThisBatch, kDigestMismatch))), ReplyOutcome::NotThisBatch);
    EXPECT_EQ(apply(std::unexpected(refused(ReplyClass::BreaksContract, kBrokenFrame))), ReplyOutcome::BreaksContract);
    expectNothingApplied();
    EXPECT_EQ(counter_.count(), 2u);
    EXPECT_EQ(counter_.lastReason(), kBrokenFrame);
}

// The server's time missing: the clock is not set, the rest applies, counted.
TEST_F(ReplyApplierTest, ServerTimeInvalid) {
    SoundReply reply = acknowledgement();
    reply.serverTimeUnixS.reset();
    EXPECT_EQ(apply(reply), ReplyOutcome::Acknowledged);
    EXPECT_EQ(journal_, (Journal{"acknowledge", "begin"}));
    EXPECT_EQ(counter_.count(), 1u);
    EXPECT_EQ(counter_.lastReason(), kServerTimeInvalid);

    SoundReply timeless = refusal();
    timeless.serverTimeUnixS.reset();
    EXPECT_EQ(apply(timeless), ReplyOutcome::BatchRefused);
    EXPECT_FALSE(clock_.set);
    EXPECT_EQ(counter_.count(), 2u);
}

// A malformed fault_ack is not applied; the rest is, counted.
TEST_F(ReplyApplierTest, FaultAckInvalid) {
    SoundReply reply = acknowledgement();
    reply.faultAckState = FaultAckDecoder::State::Malformed;
    EXPECT_EQ(apply(reply), ReplyOutcome::Acknowledged);
    EXPECT_EQ(journal_, (Journal{"clock", "acknowledge", "begin"}));
    EXPECT_EQ(counter_.lastReason(), kFaultAckInvalid);
}

// Commands without numbers: none reaches the processor; the rest applies, counted.
TEST_F(ReplyApplierTest, CmdSeqMissing) {
    const std::array<CommandPlace, 1> places{CommandPlace{false, 0, 10, 0, 4}};
    const std::array<uint8_t, 4>      payload{};
    SoundReply reply = withFaultAck(acknowledgement());
    reply.commands = places;
    reply.payload  = payload;
    EXPECT_EQ(apply(reply), ReplyOutcome::Acknowledged);
    EXPECT_EQ(journal_, (Journal{"clock", "acknowledge", "fault_ack", "begin"}));
    EXPECT_EQ(intake_.commandCount, 0u);
    EXPECT_EQ(counter_.lastReason(), kCmdSeqMissing);
}

// Two partial faults in one reply count once, with the last met.
TEST_F(ReplyApplierTest, OneReplyCountsOnce) {
    SoundReply reply = acknowledgement();
    reply.serverTimeUnixS.reset();
    reply.faultAckState = FaultAckDecoder::State::Malformed;
    apply(reply);
    EXPECT_EQ(counter_.count(), 1u);
    EXPECT_EQ(counter_.lastReason(), kFaultAckInvalid);
}

// A fault-free signed reply resets the counter: an acknowledgement or a refusal.
TEST_F(ReplyApplierTest, AFaultFreeReplyResetsTheCounter) {
    state_.count = 3;
    apply(acknowledgement());
    EXPECT_EQ(counter_.count(), 0u);
    state_.count = 3;
    apply(refusal());
    EXPECT_EQ(counter_.count(), 0u);
}

// The session's counter: a signed reply of its own batch, or a failure.
TEST(ReplyOutcome, SignedAnswers) {
    EXPECT_TRUE(isSignedAnswer(ReplyOutcome::Acknowledged));
    EXPECT_TRUE(isSignedAnswer(ReplyOutcome::BatchRefused));
    EXPECT_TRUE(isSignedAnswer(ReplyOutcome::BreaksContract));
    EXPECT_FALSE(isSignedAnswer(ReplyOutcome::Unverified));
    EXPECT_FALSE(isSignedAnswer(ReplyOutcome::NotThisBatch));
}
