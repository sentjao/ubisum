// Reading a reply: the order (envelope, version, frame, header, binding), the
// verdict of every row of tables B and C the reader decides, fault_ack's
// merging and isolation. Every reply is signed for real by the test cloud key.
#include "CoseBuilder.h"
#include "ProtoBytes.h"
#include "SampleFiles.h"
#include "TestKeys.h"
#include "protocol/constants/ProtocolLimits.h"
#include "protocol/reply/ReplyReader.h"
#include <psa/crypto.h>
#include <gtest/gtest.h>
#include <algorithm>
#include <limits>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::reply;
using namespace ubisum::tests;

namespace {

using Reason = ubisum_device_protocol_v1_ReplyFaultReason;
constexpr Reason kBrokenFrame     = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_BROKEN_FRAME;
constexpr Reason kTooMany         = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_TOO_MANY_COMMANDS;
constexpr Reason kInvalidHeader   = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_INVALID_HEADER;
constexpr Reason kVersionMismatch = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_VERSION_MISMATCH;
constexpr Reason kDeviceMismatch  = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_DEVICE_ID_MISMATCH;
constexpr Reason kBatchMismatch   = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_BATCH_MISMATCH;
constexpr Reason kDigestMismatch  = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_DIGEST_MISMATCH;

// The reply's fields.
constexpr uint32_t kV           = 1;
constexpr uint32_t kDeviceId    = 2;
constexpr uint32_t kDigest      = 3;
constexpr uint32_t kAckBatch    = 4;
constexpr uint32_t kRefused     = 5;
constexpr uint32_t kReason      = 6;
constexpr uint32_t kServerTime  = 7;
constexpr uint32_t kFaultAck    = 8;
constexpr uint32_t kCommands    = 9;
constexpr uint32_t kDeferred    = 10;
constexpr uint32_t kRetryAfter  = 11;
constexpr uint32_t kBatchId     = 17;
constexpr int64_t  kTime        = 1794562202;

Bytes command(uint32_t cmdSeq, uint32_t bodyTag = 10)
{
    return lenField(kCommands, concat({uintField(1, cmdSeq), lenField(bodyTag, {})}));
}

class ReplyReaderTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        ASSERT_EQ(keys_.add(cloudKid_, publicPointFromDer("keys/test-cloud.public.der")), PSA_SUCCESS);
        ASSERT_EQ(cloud_.status(), PSA_SUCCESS);
        std::copy(deviceKid_.begin(), deviceKid_.end(), sent_.deviceId.begin());
        sent_.batchId = kBatchId;
        std::copy(digest_.begin(), digest_.end(), sent_.digest.bytes.begin());
    }

    // The binding fields of the batch sent, and v.
    Bytes binding() const { return concat({uintField(kV, 1), lenField(kDeviceId, deviceKid_), lenField(kDigest, digest_)}); }
    // A sound acknowledgement's header.
    Bytes ackHeader() const { return concat({binding(), uintField(kAckBatch, kBatchId), intField(kServerTime, kTime)}); }
    // A sound refusal's header.
    Bytes refusalHeader(uint32_t reason = 1) const
    {
        return concat({binding(), uintField(kRefused, kBatchId), uintField(kReason, reason), intField(kServerTime, kTime)});
    }

    // Signs the payload as the cloud does and reads it; the message is kept
    // for the views the reply holds.
    std::expected<SoundReply, RefusedReply> readPayload(const Bytes& payload)
    {
        CoseParts parts;
        parts.protectedMap = canonicalProtected(cloudKid_);
        parts.payload      = payload;
        message_           = buildMessage(parts, cloud_.id());
        return reader_.read(message_, sent_);
    }

    void expectRefused(const Bytes& payload, ReplyClass replyClass, Reason reason)
    {
        const auto reply = readPayload(payload);
        ASSERT_FALSE(reply);
        EXPECT_EQ(reply.error().replyClass, replyClass);
        EXPECT_EQ(reply.error().reason, reason);
        EXPECT_FALSE(reply.error().envelopeFault);
    }

    SoundReply expectSound(const Bytes& payload)
    {
        const auto reply = readPayload(payload);
        EXPECT_TRUE(reply) << "refused with reason " << (reply ? 0 : static_cast<int>(reply.error().reason.value_or(ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_UNSPECIFIED)));
        return reply ? *reply : SoundReply{};
    }

    PsaCrypto         psa_;
    const Bytes       cloudKid_  = kidFromText(readSampleText("keys/test-cloud.kid"));
    const Bytes       deviceKid_ = kidFromText(readSampleText("keys/test-device.kid"));
    const Bytes       digest_    = jsonHex(readSampleText("vectors/batch-envelope.json"), "batch_digest");
    TestCloudKeyStore keys_;
    VolatileKey       cloud_ = VolatileKey::privateKey(privateScalarFromPem("keys/test-cloud.private.pem"), PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256));
    SentBatch         sent_;
    ReplyReader       reader_{keys_};
    Bytes             message_;
};

} // namespace

// The committed reply answers the committed batch: an acknowledgement of
// batch 17 with the server's time and one STOLEN, numbered 43.
TEST_F(ReplyReaderTest, ReadsTheVector) {
    message_ = readSampleBytes("vectors/reply-envelope.bin");
    const auto reply = reader_.read(message_, sent_);
    ASSERT_TRUE(reply);
    EXPECT_EQ(reply->kind, ReplyKind::Acknowledgement);
    EXPECT_EQ(reply->serverTimeUnixS, kTime);
    EXPECT_EQ(reply->faultAckState, FaultAckDecoder::State::Absent);
    ASSERT_EQ(reply->commands.size(), 1u);
    EXPECT_TRUE(reply->commands[0].hasCmdSeq);
    EXPECT_EQ(reply->commands[0].cmdSeq, 43u);
    EXPECT_EQ(reply->commands[0].bodyTag, 10u);
    EXPECT_FALSE(reply->serverTimeInvalid());
    EXPECT_FALSE(reply->faultAckInvalid());
}

// The backend's good replies, made by its real writer and signed with the
// test cloud key; every one answers the committed batch.
TEST_F(ReplyReaderTest, TheBackendsAcknowledgements) {
    message_ = readSampleBytes("good/reply/ack-plain.bin");
    auto reply = reader_.read(message_, sent_);
    ASSERT_TRUE(reply);
    EXPECT_EQ(reply->kind, ReplyKind::Acknowledgement);
    EXPECT_EQ(reply->serverTimeUnixS, kTime);
    EXPECT_EQ(reply->faultAckState, FaultAckDecoder::State::Absent);
    EXPECT_TRUE(reply->commands.empty());

    message_ = readSampleBytes("good/reply/ack-fault-ack.bin");
    reply = reader_.read(message_, sent_);
    ASSERT_TRUE(reply);
    EXPECT_EQ(reply->kind, ReplyKind::Acknowledgement);
    EXPECT_EQ(reply->serverTimeUnixS, kTime);
    ASSERT_EQ(reply->faultAckState, FaultAckDecoder::State::Sound);
    ASSERT_NE(reply->faultAck, nullptr);
    EXPECT_EQ(reply->faultAck->record_id, 2u);
    ASSERT_EQ(reply->faultAck->fault_ids_count, 3u);
    EXPECT_EQ(reply->faultAck->fault_ids[0], 1u);
    EXPECT_EQ(reply->faultAck->fault_ids[1], 2u);
    EXPECT_EQ(reply->faultAck->fault_ids[2], 130u);
    EXPECT_TRUE(reply->commands.empty());
}

TEST_F(ReplyReaderTest, TheBackendsRefusals) {
    const std::vector<std::pair<std::string, ubisum_device_protocol_v1_BatchRefusalReason>> samples = {
        {"refused-unknown-device", ubisum_device_protocol_v1_BatchRefusalReason_BATCH_REFUSAL_REASON_UNKNOWN_DEVICE},
        {"refused-bad-signature",  ubisum_device_protocol_v1_BatchRefusalReason_BATCH_REFUSAL_REASON_BAD_SIGNATURE},
        {"refused-server-fault",   ubisum_device_protocol_v1_BatchRefusalReason_BATCH_REFUSAL_REASON_SERVER_FAULT},
    };
    for (const auto& [name, reason] : samples)
    {
        SCOPED_TRACE(name);
        message_ = readSampleBytes("good/reply/" + name + ".bin");
        const auto reply = reader_.read(message_, sent_);
        ASSERT_TRUE(reply);
        EXPECT_EQ(reply->kind, ReplyKind::Refusal);
        EXPECT_EQ(reply->refusalReason, reason);
        EXPECT_EQ(reply->serverTimeUnixS, kTime);
    }
}

// Class 1: the envelope fails; nothing of the payload is read, no counter reason.
TEST_F(ReplyReaderTest, AnEnvelopeFaultIsClassOne) {
    Bytes message = readSampleBytes("vectors/reply-envelope.bin");
    message.back() ^= 0x01;
    const auto reply = reader_.read(message, sent_);
    ASSERT_FALSE(reply);
    EXPECT_EQ(reply.error().replyClass, ReplyClass::Unverified);
    EXPECT_EQ(reply.error().envelopeFault, envelope::EnvelopeFault::BadSignature);
    EXPECT_FALSE(reply.error().reason);
    EXPECT_TRUE(reply.error().countsTowardBackupPath());
}

// The version first: v missing or another, the probe decoding.
TEST_F(ReplyReaderTest, VersionMismatch) {
    expectRefused(concat({lenField(kDeviceId, deviceKid_), lenField(kDigest, digest_), uintField(kAckBatch, kBatchId)}),
                  ReplyClass::BreaksContract, kVersionMismatch);
    expectRefused(concat({uintField(kV, 2), lenField(kDeviceId, deviceKid_), lenField(kDigest, digest_), uintField(kAckBatch, kBatchId)}),
                  ReplyClass::BreaksContract, kVersionMismatch);
    // Another version's binding fields are not read: a v2 reply to another batch is still VersionMismatch.
    expectRefused(concat({uintField(kV, 2), lenField(kDeviceId, Bytes(16, 0x55)), lenField(40, {0x01})}), ReplyClass::BreaksContract,
                  kVersionMismatch);
    const auto reply = readPayload(uintField(kV, 2));
    ASSERT_FALSE(reply);
    EXPECT_FALSE(reply.error().countsTowardBackupPath());
}

// G-5: a probe that does not decode is a broken frame, not a version mismatch.
TEST_F(ReplyReaderTest, AProbeThatDoesNotDecodeIsABrokenFrame) {
    expectRefused({0x08, 0x01, 0x4a, 0x05, 0x08}, ReplyClass::BreaksContract, kBrokenFrame);
    expectRefused({0x4a, 0x05, 0x08, 0x08, 0x01}, ReplyClass::BreaksContract, kBrokenFrame);
}

// F-2: a cmd_seq that does not read as a 32-bit number breaks the frame; the
// largest 32-bit number is a number.
TEST_F(ReplyReaderTest, CmdSeqOfMoreThan32Bits) {
    expectRefused(concat({ackHeader(), lenField(kCommands, concat({intField(1, -1), lenField(10, {})}))}), ReplyClass::BreaksContract, kBrokenFrame);
    expectRefused(concat({ackHeader(), lenField(kCommands, concat({uintField(1, 1ull << 32), lenField(10, {})}))}), ReplyClass::BreaksContract,
                  kBrokenFrame);
    const SoundReply reply = expectSound(concat({ackHeader(), command(std::numeric_limits<uint32_t>::max())}));
    ASSERT_EQ(reply.commands.size(), 1u);
    EXPECT_EQ(reply.commands[0].cmdSeq, std::numeric_limits<uint32_t>::max());
    // A cmd_seq of the wrong wire type does not read either.
    expectRefused(concat({ackHeader(), lenField(kCommands, concat({lenField(1, {0x2b}), lenField(10, {})}))}), ReplyClass::BreaksContract, kBrokenFrame);
}

// ★26: a binding field longer than 16 bytes, or a header field of the wrong
// wire type, breaks the frame; shorter or missing is InvalidHeader.
TEST_F(ReplyReaderTest, BindingFieldLengths) {
    const Bytes rest = concat({uintField(kAckBatch, kBatchId), intField(kServerTime, kTime)});
    expectRefused(concat({uintField(kV, 1), lenField(kDeviceId, concat({deviceKid_, {0x00}})), lenField(kDigest, digest_), rest}),
                  ReplyClass::BreaksContract, kBrokenFrame);
    expectRefused(concat({uintField(kV, 1), lenField(kDeviceId, Bytes(deviceKid_.begin(), deviceKid_.end() - 1)), lenField(kDigest, digest_), rest}),
                  ReplyClass::BreaksContract, kInvalidHeader);
    expectRefused(concat({uintField(kV, 1), lenField(kDigest, digest_), rest}), ReplyClass::BreaksContract, kInvalidHeader);
    expectRefused(concat({uintField(kV, 1), lenField(kDeviceId, deviceKid_), lenField(kDigest, concat({digest_, {0x00}})), rest}),
                  ReplyClass::BreaksContract, kBrokenFrame);
    expectRefused(concat({uintField(kV, 1), lenField(kDeviceId, deviceKid_), lenField(kDigest, Bytes(digest_.begin(), digest_.end() - 1)), rest}),
                  ReplyClass::BreaksContract, kInvalidHeader);
    expectRefused(concat({uintField(kV, 1), lenField(kDeviceId, deviceKid_), rest}), ReplyClass::BreaksContract, kInvalidHeader);
    expectRefused(concat({binding(), lenField(kAckBatch, {0x11}), intField(kServerTime, kTime)}), ReplyClass::BreaksContract, kBrokenFrame);
    expectRefused(concat({uintField(kV, 1), uintField(kDeviceId, 7), lenField(kDigest, digest_), rest}), ReplyClass::BreaksContract, kBrokenFrame);
}

// The frame's structure: a length past the end, inside a command or outside.
TEST_F(ReplyReaderTest, LengthsPastTheEnd) {
    expectRefused(concat({ackHeader(), {0x4a, 0x05, 0x08, 0x01}}), ReplyClass::BreaksContract, kBrokenFrame);
    expectRefused(concat({ackHeader(), lenField(kCommands, {0x08, 0x2b, 0x52, 0x05, 0x00})}), ReplyClass::BreaksContract, kBrokenFrame);
    expectRefused(concat({ackHeader(), {0x3a, 0x05, 0x00}}), ReplyClass::BreaksContract, kBrokenFrame);
}

// G-3: commands of a wire type other than length-delimited.
TEST_F(ReplyReaderTest, CommandsOfAnotherWireType) {
    expectRefused(concat({ackHeader(), {0x48, 0x2b}}), ReplyClass::BreaksContract, kBrokenFrame);
    expectRefused(concat({ackHeader(), {0x4d, 0x01, 0x02, 0x03, 0x04}}), ReplyClass::BreaksContract, kBrokenFrame);
    expectRefused(concat({ackHeader(), {0x49, 0x08, 0x2b, 0x52, 0x00, 0x00, 0x00, 0x00, 0x00}}), ReplyClass::BreaksContract, kBrokenFrame);
}

// The places table: 16 commands taken, a 17th is TooManyCommands.
TEST_F(ReplyReaderTest, SixteenCommandsAndNoMore) {
    Bytes payload = ackHeader();
    for (uint32_t seq = 1; seq <= 16; ++seq)
    {
        payload = concat({payload, command(seq)});
    }
    const SoundReply reply = expectSound(payload);
    ASSERT_EQ(reply.commands.size(), 16u);
    EXPECT_EQ(reply.commands[15].cmdSeq, 16u);
    expectRefused(concat({payload, command(17)}), ReplyClass::BreaksContract, kTooMany);
}

// Each place is the whole Command: its bytes in the payload are the
// command's own, and only its number and body's field number are read.
TEST_F(ReplyReaderTest, PlacesAreTheWholeCommands) {
    const Bytes first  = concat({uintField(1, 5), lenField(11, {0x08, 0x01})});
    const Bytes second = concat({lenField(13, {0x0a, 0x00}), uintField(1, 6), uintField(99, 3)});
    const SoundReply reply = expectSound(concat({ackHeader(), lenField(kCommands, first), lenField(kCommands, second)}));
    ASSERT_EQ(reply.commands.size(), 2u);
    const auto bytesOf = [&reply](const CommandPlace& place) {
        const auto slice = reply.payload.subspan(place.offset, place.length);
        return Bytes(slice.begin(), slice.end());
    };
    EXPECT_EQ(bytesOf(reply.commands[0]), first);
    EXPECT_EQ(bytesOf(reply.commands[1]), second);
    EXPECT_EQ(reply.commands[0].bodyTag, 11u);
    EXPECT_EQ(reply.commands[1].bodyTag, 13u);
    EXPECT_EQ(reply.commands[1].cmdSeq, 6u);
}

// The last value counts when a field repeats, as protobuf reads it; a command
// without cmd_seq, or an empty one, reads (its fault is the commands').
TEST_F(ReplyReaderTest, RepeatedFieldsAndEmptyCommands) {
    const SoundReply reply = expectSound(concat({ackHeader(), lenField(kCommands, concat({uintField(1, 5), lenField(10, {}), uintField(1, 7), lenField(12, {})})),
                                                  lenField(kCommands, lenField(10, {})), lenField(kCommands, {}), command(0)}));
    ASSERT_EQ(reply.commands.size(), 4u);
    EXPECT_EQ(reply.commands[0].cmdSeq, 7u);
    EXPECT_EQ(reply.commands[0].bodyTag, 12u);
    EXPECT_FALSE(reply.commands[1].hasCmdSeq);
    EXPECT_FALSE(reply.commands[2].hasCmdSeq);
    EXPECT_EQ(reply.commands[2].bodyTag, 0u);
    EXPECT_EQ(reply.commands[2].length, 0u);
    EXPECT_TRUE(reply.commands[3].hasCmdSeq);
    EXPECT_EQ(reply.commands[3].cmdSeq, 0u);
}

// The binding after the whole walk: the header may come after the commands.
TEST_F(ReplyReaderTest, HeaderAfterTheCommands) {
    const SoundReply reply = expectSound(concat({command(43), command(44), ackHeader()}));
    EXPECT_EQ(reply.kind, ReplyKind::Acknowledgement);
    EXPECT_EQ(reply.commands.size(), 2u);
}

// ★14 and the header's shape.
TEST_F(ReplyReaderTest, HeaderShape) {
    const Bytes time = intField(kServerTime, kTime);
    expectRefused(concat({binding(), time}), ReplyClass::BreaksContract, kInvalidHeader);
    expectRefused(concat({binding(), uintField(kAckBatch, kBatchId), uintField(kRefused, kBatchId), uintField(kReason, 1), time}),
                  ReplyClass::BreaksContract, kInvalidHeader);
    expectRefused(concat({binding(), uintField(kRefused, kBatchId), time}), ReplyClass::BreaksContract, kInvalidHeader);
    expectRefused(concat({binding(), uintField(kAckBatch, kBatchId), uintField(kReason, 1), time}), ReplyClass::BreaksContract, kInvalidHeader);
    expectRefused(concat({binding(), uintField(kAckBatch, kBatchId), uintField(kReason, 0), time}), ReplyClass::BreaksContract, kInvalidHeader);
}

// A deferral is InvalidHeader in this firmware, alone or with another kind.
TEST_F(ReplyReaderTest, ADeferralIsAnInvalidHeader) {
    const Bytes time = intField(kServerTime, kTime);
    expectRefused(concat({binding(), uintField(kDeferred, kBatchId), uintField(kRetryAfter, 5), time}), ReplyClass::BreaksContract, kInvalidHeader);
    expectRefused(concat({binding(), uintField(kDeferred, kBatchId), time}), ReplyClass::BreaksContract, kInvalidHeader);
    expectRefused(concat({ackHeader(), uintField(kDeferred, kBatchId)}), ReplyClass::BreaksContract, kInvalidHeader);
    expectRefused(concat({refusalHeader(), uintField(kDeferred, kBatchId)}), ReplyClass::BreaksContract, kInvalidHeader);
    // The backend's deferral too, until the firmware reads deferrals.
    message_ = readSampleBytes("good/reply/deferred-plain.bin");
    const auto deferral = reader_.read(message_, sent_);
    ASSERT_FALSE(deferral);
    EXPECT_EQ(deferral.error().reason, kInvalidHeader);
    // retry_after_s alone is ignored.
    EXPECT_EQ(expectSound(concat({ackHeader(), uintField(kRetryAfter, 5)})).kind, ReplyKind::Acknowledgement);
}

// A refusal of any reason is a refusal: an unknown one, and 0 when present.
TEST_F(ReplyReaderTest, RefusalReasons) {
    for (const uint32_t reason : {1u, 6u, 0u, 99u})
    {
        SCOPED_TRACE(reason);
        const SoundReply reply = expectSound(refusalHeader(reason));
        EXPECT_EQ(reply.kind, ReplyKind::Refusal);
        EXPECT_EQ(static_cast<uint32_t>(reply.refusalReason), reason);
        EXPECT_FALSE(reply.serverTimeInvalid());
    }
}

// The binding: class 2, counted toward the backup path; the refusal is bound
// by its refused_batch.
TEST_F(ReplyReaderTest, Binding) {
    const Bytes rest = concat({uintField(kAckBatch, kBatchId), intField(kServerTime, kTime)});
    Bytes otherDevice = deviceKid_;
    otherDevice[0] ^= 0x01;
    expectRefused(concat({uintField(kV, 1), lenField(kDeviceId, otherDevice), lenField(kDigest, digest_), rest}), ReplyClass::NotThisBatch,
                  kDeviceMismatch);
    Bytes otherDigest = digest_;
    otherDigest[15] ^= 0x01;
    expectRefused(concat({uintField(kV, 1), lenField(kDeviceId, deviceKid_), lenField(kDigest, otherDigest), rest}), ReplyClass::NotThisBatch,
                  kDigestMismatch);
    // F-3: an old signed reply to the previous batch.
    expectRefused(concat({binding(), uintField(kAckBatch, kBatchId - 1), intField(kServerTime, kTime)}), ReplyClass::NotThisBatch, kBatchMismatch);
    expectRefused(concat({binding(), uintField(kRefused, kBatchId + 1), uintField(kReason, 1), intField(kServerTime, kTime)}), ReplyClass::NotThisBatch,
                  kBatchMismatch);
    const auto reply = readPayload(concat({binding(), uintField(kAckBatch, kBatchId - 1)}));
    ASSERT_FALSE(reply);
    EXPECT_TRUE(reply.error().countsTowardBackupPath());
    // The shape before the binding: another device and no digest is InvalidHeader.
    expectRefused(concat({uintField(kV, 1), lenField(kDeviceId, otherDevice), rest}), ReplyClass::BreaksContract, kInvalidHeader);
}

// The server's time: missing or below the floor is the partial fault, in an
// acknowledgement and a refusal alike; the floor itself is a time.
TEST_F(ReplyReaderTest, ServerTime) {
    const Bytes ack = concat({binding(), uintField(kAckBatch, kBatchId)});
    EXPECT_TRUE(expectSound(ack).serverTimeInvalid());
    EXPECT_TRUE(expectSound(concat({ack, intField(kServerTime, constants::kTimeFloorUnixS - 1)})).serverTimeInvalid());
    EXPECT_TRUE(expectSound(concat({ack, intField(kServerTime, -1)})).serverTimeInvalid());
    EXPECT_EQ(expectSound(concat({ack, intField(kServerTime, constants::kTimeFloorUnixS)})).serverTimeUnixS, constants::kTimeFloorUnixS);
    const SoundReply refusal = expectSound(concat({binding(), uintField(kRefused, kBatchId), uintField(kReason, 1)}));
    EXPECT_EQ(refusal.kind, ReplyKind::Refusal);
    EXPECT_TRUE(refusal.serverTimeInvalid());
}

// A sound fault_ack, and its rules: record_id set and not 0, at least one id,
// no id 0, 34 ids at most.
TEST_F(ReplyReaderTest, FaultAck) {
    SoundReply reply = expectSound(concat({ackHeader(), lenField(kFaultAck, concat({uintField(1, 7), uintField(2, 9), uintField(2, 10)}))}));
    ASSERT_EQ(reply.faultAckState, FaultAckDecoder::State::Sound);
    ASSERT_NE(reply.faultAck, nullptr);
    EXPECT_EQ(reply.faultAck->record_id, 7u);
    ASSERT_EQ(reply.faultAck->fault_ids_count, 2u);
    EXPECT_EQ(reply.faultAck->fault_ids[1], 10u);

    Bytes ids;
    for (uint32_t id = 1; id <= 34; ++id)
    {
        ids = concat({ids, varint(id)});
    }
    reply = expectSound(concat({ackHeader(), lenField(kFaultAck, concat({uintField(1, 7), lenField(2, ids)}))}));
    EXPECT_EQ(reply.faultAckState, FaultAckDecoder::State::Sound);
    EXPECT_EQ(reply.faultAck->fault_ids_count, 34u);

    const std::vector<std::pair<std::string, Bytes>> malformed = {
        {"no record_id", uintField(2, 9)},
        {"record_id 0", concat({uintField(1, 0), uintField(2, 9)})},
        {"no ids", uintField(1, 7)},
        {"an id 0", concat({uintField(1, 7), uintField(2, 9), uintField(2, 0)})},
        {"35 ids", concat({uintField(1, 7), lenField(2, concat({ids, varint(35)}))})},
        {"does not decode", {0x08}},
        {"empty", {}},
    };
    for (const auto& [name, content] : malformed)
    {
        SCOPED_TRACE(name);
        reply = expectSound(concat({ackHeader(), lenField(kFaultAck, content)}));
        EXPECT_EQ(reply.faultAckState, FaultAckDecoder::State::Malformed);
        EXPECT_TRUE(reply.faultAckInvalid());
        EXPECT_EQ(reply.faultAck, nullptr);
        EXPECT_FALSE(reply.serverTimeInvalid());
    }
}

// G-2: every occurrence merged, as protobuf does.
TEST_F(ReplyReaderTest, FaultAckOccurrencesMerge) {
    SoundReply reply = expectSound(concat({ackHeader(), {0x42, 0x02, 0x08, 0x07}, {0x42, 0x02, 0x10, 0x09}}));
    ASSERT_EQ(reply.faultAckState, FaultAckDecoder::State::Sound);
    EXPECT_EQ(reply.faultAck->record_id, 7u);
    ASSERT_EQ(reply.faultAck->fault_ids_count, 1u);
    EXPECT_EQ(reply.faultAck->fault_ids[0], 9u);

    reply = expectSound(concat({ackHeader(), {0x42, 0x04, 0x08, 0x07, 0x10, 0x09}, {0x42, 0x00}}));
    ASSERT_EQ(reply.faultAckState, FaultAckDecoder::State::Sound);
    EXPECT_EQ(reply.faultAck->record_id, 7u);
    EXPECT_EQ(reply.faultAck->fault_ids_count, 1u);
}

// H-1: 35 ids over two packed occurrences, as Google.Protobuf writes them,
// then the server's time: fault_ack is malformed, the frame and the time sound.
// The same ids unpacked: the same verdict.
TEST_F(ReplyReaderTest, ThirtyFiveIdsInTwoPieces) {
    const Bytes packed = concat({{0x42, 0x18, 0x08, 0x07, 0x12, 0x14}, Bytes(20, 0x09), {0x42, 0x11, 0x12, 0x0f}, Bytes(15, 0x09)});
    SoundReply reply = expectSound(concat({binding(), uintField(kAckBatch, kBatchId), packed, intField(kServerTime, kTime)}));
    EXPECT_EQ(reply.faultAckState, FaultAckDecoder::State::Malformed);
    EXPECT_EQ(reply.serverTimeUnixS, kTime);

    Bytes first = uintField(1, 7);
    for (int i = 0; i < 20; ++i)
    {
        first = concat({first, uintField(2, 9)});
    }
    Bytes second;
    for (int i = 0; i < 15; ++i)
    {
        second = concat({second, uintField(2, 9)});
    }
    reply = expectSound(concat({binding(), uintField(kAckBatch, kBatchId), lenField(kFaultAck, first), lenField(kFaultAck, second), intField(kServerTime, kTime)}));
    EXPECT_EQ(reply.faultAckState, FaultAckDecoder::State::Malformed);
    EXPECT_EQ(reply.serverTimeUnixS, kTime);
}

// A broken piece, then the server's time: the walk goes on, the time is read.
TEST_F(ReplyReaderTest, ABrokenPieceDoesNotStopTheWalk) {
    const SoundReply reply = expectSound(concat({binding(), uintField(kAckBatch, kBatchId), lenField(kFaultAck, {0x12, 0x05, 0x01}), intField(kServerTime, kTime)}));
    EXPECT_EQ(reply.faultAckState, FaultAckDecoder::State::Malformed);
    EXPECT_EQ(reply.serverTimeUnixS, kTime);
}

// H-1, the decoder's lifecycle: a malformed piece then a valid one stays
// malformed; the next reply starts fresh.
TEST_F(ReplyReaderTest, TheDecoderStartsFreshForEachReply) {
    SoundReply reply = expectSound(concat({binding(), uintField(kAckBatch, kBatchId), lenField(kFaultAck, {0x12, 0x05, 0x01}),
                                           lenField(kFaultAck, concat({uintField(1, 7), uintField(2, 9)})), intField(kServerTime, kTime)}));
    EXPECT_EQ(reply.faultAckState, FaultAckDecoder::State::Malformed);
    EXPECT_EQ(reply.serverTimeUnixS, kTime);

    reply = expectSound(concat({ackHeader(), lenField(kFaultAck, concat({uintField(1, 8), uintField(2, 3)}))}));
    ASSERT_EQ(reply.faultAckState, FaultAckDecoder::State::Sound);
    EXPECT_EQ(reply.faultAck->record_id, 8u);
    ASSERT_EQ(reply.faultAck->fault_ids_count, 1u);
    EXPECT_EQ(reply.faultAck->fault_ids[0], 3u);
}

// G-3: fault_ack of the wrong wire type is malformed, the rest applies.
TEST_F(ReplyReaderTest, FaultAckOfAnotherWireType) {
    for (const Bytes& field : {Bytes{0x40, 0x07}, Bytes{0x41, 0x08, 0x07, 0x10, 0x09, 0x10, 0x0a, 0x10, 0x0b}})
    {
        const SoundReply reply = expectSound(concat({binding(), uintField(kAckBatch, kBatchId), field, intField(kServerTime, kTime)}));
        EXPECT_EQ(reply.faultAckState, FaultAckDecoder::State::Malformed);
        EXPECT_EQ(reply.serverTimeUnixS, kTime);
    }
}

// In a refusal fault_ack and commands are ignored, without a verdict.
TEST_F(ReplyReaderTest, ARefusalIgnoresFaultAckAndCommands) {
    const SoundReply reply = expectSound(concat({refusalHeader(), lenField(kFaultAck, {0x08}), command(43), command(42)}));
    EXPECT_EQ(reply.kind, ReplyKind::Refusal);
    EXPECT_EQ(reply.faultAckState, FaultAckDecoder::State::Absent);
    EXPECT_FALSE(reply.faultAckInvalid());
    EXPECT_TRUE(reply.commands.empty());
}
