// The session's task over the real desks, the real F1 outbox and real signed
// replies: the order to run, batch after batch, the failure that ends the
// session, the counter and the retry ladder, the limit. The loop's pass runs
// inside the session's waits.
#include "CoseBuilder.h"
#include "ProtoBytes.h"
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
#include "core/session/SessionCounters.h"
#include "loop/ActivityRig.h"
#include "loop/FakeWakeSignal.h"
#include "loop/HostLock.h"
#include "protocol/reply/ReplyApplier.h"
#include "protocol/reply/ReplyDelivery.h"
#include "protocol/reply/ReplyReader.h"
#include "protocol/session/ExchangeDesk.h"
#include "protocol/session/Session.h"
#include "services/FakeFaultBacklog.h"
#include "services/FakeLog.h"
#include <psa/crypto.h>
#include <gtest/gtest.h>
#include <algorithm>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <vector>

using namespace ubisum;
using namespace ubisum::session;
using namespace ubisum::tests;

namespace {

constexpr uint64_t kMin = 60'000'000ULL;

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

class FixedUtcClock : public IUtcClock {
public:
    void setFromServer(int64_t unixS) override { time = UtcTime{unixS, 0}; }
    std::optional<UtcTime> now() const override { return time; }
    std::optional<UtcTime> time;
};

// The session's timer as the loop keeps it: due when armed at 0, not due
// when armed later or cancelled; consume() takes a due one.
class RecordingTimers : public IServiceTimers {
public:
    void arm(ServiceTimer, uint64_t delayUs) override
    {
        armed.push_back(delayUs);
        due = delayUs == 0;
    }
    void cancel(ServiceTimer) override
    {
        ++cancels;
        due = false;
    }
    bool consume(ServiceTimer) override
    {
        ++consumes;
        const bool was = due;
        due = false;
        return was;
    }
    std::vector<uint64_t> armed;
    int                   cancels  = 0;
    int                   consumes = 0;
    bool                  due      = false;
};

// Answers each request as the test says: the reply's payload for the batch,
// or a failure.
class ScriptedTransport : public ITransport {
public:
    using Answer = std::function<std::optional<Bytes>(std::span<const uint8_t> request)>;
    std::optional<size_t> exchange(OpToken, std::span<const uint8_t> request, std::span<uint8_t> reply) override
    {
        ++exchanges;
        if (!answer)
            return std::nullopt;
        const std::optional<Bytes> bytes = answer(request);
        if (!bytes)
            return std::nullopt;
        std::copy(bytes->begin(), bytes->end(), reply.begin());
        return bytes->size();
    }
    Answer answer;
    int    exchanges = 0;
};

OutboxItem item(MessageType type)
{
    OutboxItem i;
    i.type = type;
    return i;
}

class SessionTest : public ::testing::Test {
protected:
    SessionTest()
    {
        std::memset(static_cast<void*>(&record_), 0, sizeof record_);   // Raw RTC memory.
        std::memset(static_cast<void*>(&counterRecord_), 0, sizeof counterRecord_);
        epoch_.start(ResetReason::PowerOn);
        seqs_.start();
        batchIds_.start();
        outbox_.start();
        counters_.start();
        EXPECT_EQ(keys_.add(cloudKid_, publicPointFromDer("keys/test-cloud.public.der")), PSA_SUCCESS);
        std::copy(deviceKidBytes_.begin(), deviceKidBytes_.end(), deviceKid_.begin());
        image_.fwVersion = "0.1.0";
        batches_.bindSessionBell(bell_);
        replies_.bindSessionBell(bell_);
        outbox_.bindSessionTimer(timers_);
        bell_.onWait = [this] { desk_.step(0, intake_); };   // The loop's pass, while the session waits.
        session_.start({});
    }

    ItemSeq queue(OutboxItem i)
    {
        i.seq = outbox_.takeSeq();
        outbox_.enqueue(i);
        return i.seq;
    }

    // The batch's digest, as the server computes it: SHA-256 over the array of
    // the protected header, the payload and the signature, each as sent.
    static Bytes digestOf(std::span<const uint8_t> message)
    {
        constexpr size_t kProtected = 22;   // 55 A2 01 26 04 50 <16>
        Bytes input{0x83};
        input.insert(input.end(), message.begin() + 2, message.begin() + 2 + kProtected);
        input.insert(input.end(), message.begin() + 2 + kProtected + 1, message.end());
        std::array<uint8_t, 32> hash{};
        size_t length = 0;
        EXPECT_EQ(psa_hash_compute(PSA_ALG_SHA_256, input.data(), input.size(), hash.data(), hash.size(), &length), PSA_SUCCESS);
        return Bytes(hash.begin(), hash.begin() + 16);
    }

    Bytes sign(const Bytes& payload)
    {
        CoseParts parts;
        parts.protectedMap = canonicalProtected(cloudKid_);
        parts.payload      = payload;
        return buildMessage(parts, cloud_.id());
    }

    // The batch numbers run 1, 2, ...: the n-th exchange answers batch n.
    ScriptedTransport::Answer acknowledging()
    {
        return [this](std::span<const uint8_t> request) -> std::optional<Bytes> {
            ++answeredBatch_;
            return sign(concat({uintField(1, 1), lenField(2, deviceKidBytes_), lenField(3, digestOf(request)),
                                uintField(4, answeredBatch_), intField(7, 1794562202)}));
        };
    }

    ScriptedTransport::Answer refusing()
    {
        return [this](std::span<const uint8_t> request) -> std::optional<Bytes> {
            ++answeredBatch_;
            return sign(concat({uintField(1, 1), lenField(2, deviceKidBytes_), lenField(3, digestOf(request)),
                                uintField(5, answeredBatch_), uintField(6, 1), intField(7, 1794562202)}));
        };
    }

    // The machine's request, the loop's notice of the due timer, the session.
    // The request's own arming is not kept in `armed`: the tests look at what
    // the session armed.
    void requestAndServe()
    {
        outbox_.requestSession();
        EXPECT_EQ(timers_.armed.back(), 0u);
        timers_.armed.pop_back();
        session_.onServiceTimerDue(ServiceTimer::SessionRetry);
        session_.serve();
    }

    PsaCrypto                psa_;
    fakes::ActivityRig       rig_;
    fakes::HostLock          lock_;
    MemoryNumberStore        store_;
    NumberBlockState         seqState_;
    NumberBlockState         batchIdState_;
    BootEpochState           epochState_;
    fakes::FakeLog           log_;
    FixedUtcClock            utc_;
    BootEpoch                epoch_{store_, epochState_, log_};
    NumberBlock              seqs_{NumberKind::SeqIssuedUpTo, 16, store_, seqState_, log_};
    NumberBlock              batchIds_{NumberKind::BatchIdIssuedUpTo, 16, store_, batchIdState_, log_};
    OutboxRecordData         record_;
    F1Outbox                 outbox_{record_, seqs_, epoch_, rig_.clock, utc_, log_};
    SessionCounterData       counterRecord_;
    SessionCounters          counters_{counterRecord_, log_};
    fakes::FakeFaultBacklog  faults_;
    reply::ReplyFaultState   replyFaultState_;
    reply::ReplyFaultCounter replyFaults_{replyFaultState_};
    TestSigner               signer_{privateScalarFromPem("keys/test-device.private.pem")};
    const Bytes              cloudKid_       = kidFromText(readSampleText("keys/test-cloud.kid"));
    const Bytes              deviceKidBytes_ = kidFromText(readSampleText("keys/test-device.kid"));
    envelope::Kid            deviceKid_{};
    TestCloudKeyStore        keys_;
    VolatileKey              cloud_ = VolatileKey::privateKey(privateScalarFromPem("keys/test-cloud.private.pem"), PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256));
    fakes::FakeWakeSignal    loopWake_;
    fakes::FakeWakeSignal    bell_;
    fakes::FakeCommandIntake intake_;
    batch::DeviceIdentity    image_;
    BatchDeskDeps            batchDeps_{outbox_, faults_, batchIds_, epoch_, rig_.clock, utc_, replyFaults_, signer_, loopWake_, log_};
    BatchDesk                batches_{batchDeps_, [this] {
                                 envelope::Kid kid{};
                                 std::copy(deviceKidBytes_.begin(), deviceKidBytes_.end(), kid.begin());
                                 return kid;
                             }(), image_};
    reply::ReplyReader       reader_{keys_};
    reply::ReplyApplier      applier_{utc_, outbox_, faults_, replyFaults_, log_};
    reply::ReplyDelivery     replies_{reader_, applier_, loopWake_};
    ExchangeDesk             desk_{batches_, replies_};
    ScriptedTransport        transport_;
    RecordingTimers          timers_;
    Session                  session_{rig_.deps, lock_, SessionDeps{batches_, replies_, transport_, counters_, timers_, bell_, rig_.clock, log_}};
    uint32_t                 answeredBatch_ = 0;
};

} // namespace

// Nothing ordered: no session.
TEST_F(SessionTest, NothingOrderedNoSession) {
    queue(item(MessageType::Heartbeat));
    session_.serve();
    EXPECT_EQ(transport_.exchanges, 0);
    EXPECT_EQ(timers_.consumes, 0);
}

// A request: the batch acknowledged, the outbox empty, the counter 0, no retry.
TEST_F(SessionTest, AnAcknowledgedSession) {
    queue(item(MessageType::Hello));
    queue(item(MessageType::Heartbeat));
    counters_.failure();
    transport_.answer = acknowledging();
    requestAndServe();
    EXPECT_EQ(transport_.exchanges, 1);
    EXPECT_TRUE(outbox_.isEmpty());
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 0u);
    EXPECT_TRUE(timers_.armed.empty());
    EXPECT_EQ(timers_.consumes, 1);       // The request's timer, taken inside the operation.
    EXPECT_FALSE(timers_.due);
    EXPECT_TRUE(utc_.now());              // The clock from the reply.
    EXPECT_FALSE(session_.busy());
}

// A failed exchange ends the session: the item stays; the ladder's steps.
TEST_F(SessionTest, TheLadder) {
    queue(item(MessageType::Heartbeat));
    for (uint64_t step : {1, 2, 5, 15, 30, 60, 120})
    {
        requestAndServe();
        ASSERT_FALSE(timers_.armed.empty());
        EXPECT_EQ(timers_.armed.back(), step * kMin);
    }
    const size_t armedBefore = timers_.armed.size();
    requestAndServe();
    EXPECT_EQ(timers_.armed.size(), armedBefore);   // Past the end: no retry.
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 8u);
    EXPECT_FALSE(outbox_.isEmpty());
    EXPECT_EQ(transport_.exchanges, 8);
}

// The retry due: a session, its timer taken inside the operation.
TEST_F(SessionTest, TheRetryOpensASession) {
    queue(item(MessageType::Heartbeat));
    timers_.due = true;
    transport_.answer = acknowledging();
    session_.onServiceTimerDue(ServiceTimer::SessionRetry);
    session_.serve();
    EXPECT_EQ(timers_.consumes, 1);
    EXPECT_EQ(timers_.cancels, 0);
    EXPECT_TRUE(outbox_.isEmpty());
}

// A signed refusal: the session ends, the item stays, the counter 0, no retry.
TEST_F(SessionTest, ASignedRefusal) {
    queue(item(MessageType::Heartbeat));
    counters_.failure();
    counters_.failure();
    transport_.answer = refusing();
    requestAndServe();
    EXPECT_FALSE(outbox_.isEmpty());
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 0u);
    EXPECT_TRUE(timers_.armed.empty());
}

// A reply about another batch is a failure of the counter.
TEST_F(SessionTest, AnotherBatchCounts) {
    queue(item(MessageType::Heartbeat));
    answeredBatch_ = 40;
    transport_.answer = acknowledging();
    requestAndServe();
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 1u);
    EXPECT_EQ(timers_.armed, (std::vector<uint64_t>{kMin}));
}

// After an acknowledgement, an item that came during the exchange goes in the
// next batch of the same session.
TEST_F(SessionTest, BatchAfterBatch) {
    queue(item(MessageType::Heartbeat));
    const auto ack = acknowledging();
    transport_.answer = [&](std::span<const uint8_t> request) {
        if (transport_.exchanges == 1)
        {
            queue(item(MessageType::Heartbeat));
        }
        return ack(request);
    };
    requestAndServe();
    EXPECT_EQ(transport_.exchanges, 2);
    EXPECT_TRUE(outbox_.isEmpty());
}

// No room for another exchange: an urgent item left opens a session at once;
// a HEARTBEAT waits.
TEST_F(SessionTest, NoRoomForAnotherExchange) {
    queue(item(MessageType::Heartbeat));
    const auto ack = acknowledging();
    transport_.answer = [&](std::span<const uint8_t> request) {
        queue(item(MessageType::Hello));
        rig_.clock.now += Session::kLimitUs - Session::kExchangeWorstUs + 1;
        return ack(request);
    };
    requestAndServe();
    EXPECT_EQ(transport_.exchanges, 1);
    EXPECT_EQ(timers_.armed, (std::vector<uint64_t>{0}));
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 0u);
}

// The reply's commands keep the processor busy past the session's limit: the
// probe for an urgent item left does not wait for the reply to settle; it
// finds the HELLO and opens the next session at once.
TEST_F(SessionTest, AnUrgentItemLeftWhileTheReplySettles) {
    queue(item(MessageType::Heartbeat));
    const auto ack = acknowledging();
    transport_.answer = [&](std::span<const uint8_t> request) {
        queue(item(MessageType::Hello));
        rig_.clock.now += Session::kLimitUs - Session::kExchangeWorstUs + 1;
        return ack(request);
    };
    bell_.onWait = [this] {
        if (replies_.isFree())
        {
            intake_.idle = true;
        }
        desk_.step(0, intake_);
        if (!replies_.isFree())
        {
            intake_.idle = false;   // Applied: its commands hold the processor.
        }
    };
    requestAndServe();
    EXPECT_EQ(transport_.exchanges, 1);
    EXPECT_FALSE(replies_.isFree());
    EXPECT_EQ(timers_.armed, (std::vector<uint64_t>{0}));
}

// A probe the session's time cuts short opens the next session at once: it
// cannot say that no urgent item is left.
TEST_F(SessionTest, AProbeCutShortOpensTheNextSession) {
    queue(item(MessageType::Heartbeat));
    const auto ack = acknowledging();
    transport_.answer = [&](std::span<const uint8_t> request) {
        rig_.clock.now += Session::kLimitUs - Session::kExchangeWorstUs + 1;
        return ack(request);
    };
    int passesAfterExchange = 0;
    bell_.onWait = [&] {
        // The loop builds the batch and applies the reply, then stops: it
        // never answers the probe.
        if (transport_.exchanges == 0 || passesAfterExchange++ == 0)
        {
            desk_.step(0, intake_);
            return;
        }
        rig_.clock.now += secondsToUs(10);
    };
    requestAndServe();
    EXPECT_EQ(transport_.exchanges, 1);
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 0u);
    EXPECT_EQ(timers_.armed, (std::vector<uint64_t>{0}));
}

// A request made during a failed session waits for the retry with the rest:
// the ladder re-arms the timer after the request's notice, and the order the
// notice left finds it not due.
TEST_F(SessionTest, ARequestDuringAFailedSessionWaitsForTheRetry) {
    queue(item(MessageType::Heartbeat));
    transport_.answer = [&](std::span<const uint8_t>) -> std::optional<Bytes> {
        outbox_.requestSession();
        session_.onServiceTimerDue(ServiceTimer::SessionRetry);
        return std::nullopt;
    };
    requestAndServe();
    EXPECT_EQ(timers_.armed, (std::vector<uint64_t>{0, kMin}));
    session_.serve();
    EXPECT_EQ(transport_.exchanges, 1);
    EXPECT_EQ(timers_.consumes, 2);
    EXPECT_FALSE(session_.busy());
}

// The loop never builds within the session's time: the request is
// abandoned, the session counts a failure and arms the ladder; the next
// session finds the desk free and sends.
TEST_F(SessionTest, TheLoopSilentWhileItShouldBuild) {
    queue(item(MessageType::Heartbeat));
    bell_.onWait = [this] { rig_.clock.now += secondsToUs(10); };   // The loop never runs.
    requestAndServe();
    EXPECT_EQ(transport_.exchanges, 0);
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 1u);
    EXPECT_EQ(timers_.armed, (std::vector<uint64_t>{kMin}));
    EXPECT_FALSE(session_.busy());

    bell_.onWait = [this] { desk_.step(0, intake_); };
    transport_.answer = acknowledging();
    requestAndServe();
    EXPECT_EQ(transport_.exchanges, 1);
    EXPECT_TRUE(outbox_.isEmpty());
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 0u);
}

// The loop builds but never applies the reply within the session's
// time: the reply is dropped unread (its items stay), a failure, the ladder;
// the next session sends the items again.
TEST_F(SessionTest, TheLoopSilentWhileItShouldApply) {
    queue(item(MessageType::Heartbeat));
    bell_.onWait = [this] {
        batches_.step(intake_);
        rig_.clock.now += secondsToUs(10);
    };
    transport_.answer = acknowledging();
    requestAndServe();
    EXPECT_EQ(transport_.exchanges, 1);
    EXPECT_FALSE(outbox_.isEmpty());
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 1u);
    EXPECT_EQ(timers_.armed, (std::vector<uint64_t>{kMin}));

    bell_.onWait = [this] { desk_.step(0, intake_); };
    requestAndServe();
    EXPECT_EQ(transport_.exchanges, 2);
    EXPECT_TRUE(outbox_.isEmpty());
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 0u);
}

// A request made during an acknowledged session opens another one after it,
// which ends at once with nothing to send.
TEST_F(SessionTest, ARequestDuringAnAcknowledgedSessionOpensAnother) {
    queue(item(MessageType::Heartbeat));
    const auto ack = acknowledging();
    transport_.answer = [&](std::span<const uint8_t> request) {
        outbox_.requestSession();
        session_.onServiceTimerDue(ServiceTimer::SessionRetry);
        return ack(request);
    };
    requestAndServe();
    EXPECT_TRUE(timers_.due);
    session_.serve();
    EXPECT_EQ(transport_.exchanges, 1);
    EXPECT_EQ(timers_.consumes, 2);
    EXPECT_FALSE(timers_.due);
    EXPECT_TRUE(outbox_.isEmpty());
}
