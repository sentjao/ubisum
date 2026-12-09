// The two header maxima of ProtocolLimits.h, which no nanopb macro gives:
// each header encoded with every field at its maximum. A new header field
// makes the encoding longer and fails here until the constant follows.
#include "protocol/constants/ProtocolLimits.h"
#include <gtest/gtest.h>
#include <pb_encode.h>
#include <cstdint>
#include <cstring>

using namespace ubisum::constants;

namespace {

size_t encodedSize(const pb_msgdesc_t* fields, const void* message)
{
    size_t size = 0;
    EXPECT_TRUE(pb_get_encoded_size(&size, fields, message));
    return size;
}

} // namespace

TEST(ProtocolLimits, BatchHeaderMax)
{
    ubisum_device_protocol_v1_Batch batch = ubisum_device_protocol_v1_Batch_init_zero;
    batch.has_v = true;
    batch.v = UINT32_MAX;
    batch.has_device_id = true;
    batch.device_id.size = sizeof(batch.device_id.bytes);
    std::memset(batch.device_id.bytes, 0xFF, sizeof(batch.device_id.bytes));
    batch.has_boot_epoch = true;
    batch.boot_epoch = UINT32_MAX;
    batch.has_batch_id = true;
    batch.batch_id = UINT32_MAX;
    batch.has_last_cmd_seq = true;
    batch.last_cmd_seq = UINT32_MAX;
    batch.has_config_hash = true;
    batch.config_hash.size = sizeof(batch.config_hash.bytes);
    std::memset(batch.config_hash.bytes, 0xFF, sizeof(batch.config_hash.bytes));
    batch.has_reply_timeout_s = true;
    batch.reply_timeout_s = UINT32_MAX;
    batch.has_reply_faults = true;
    batch.reply_faults.has_count = true;
    batch.reply_faults.count = UINT32_MAX;
    batch.reply_faults.has_last_reason = true;
    batch.reply_faults.last_reason = _ubisum_device_protocol_v1_ReplyFaultReason_MAX;

    EXPECT_EQ(encodedSize(ubisum_device_protocol_v1_Batch_fields, &batch), kBatchHeaderMax);
}

TEST(ProtocolLimits, ItemHeaderMax)
{
    ubisum_device_protocol_v1_Item item = ubisum_device_protocol_v1_Item_init_zero;
    item.has_seq = true;
    item.seq = UINT32_MAX;
    item.has_ts_unix_s = true;
    item.ts_unix_s = -1;  // A negative int64 takes the longest varint, ten bytes.
    item.has_sync_age_s = true;
    item.sync_age_s = UINT32_MAX;
    item.has_age_ms = true;
    item.age_ms = UINT64_MAX;
    item.has_incident_id = true;
    item.incident_id = UINT32_MAX;

    EXPECT_EQ(encodedSize(ubisum_device_protocol_v1_Item_fields, &item), kItemHeaderMax);
}

// The outcomes of one reply as the spec counts them: 178 bytes
// an outcome, 2 924 the batch.
TEST(ProtocolLimits, OutcomesOfOneReply)
{
    EXPECT_EQ(kOutcomeItemMax, 178u);
    EXPECT_EQ(kBatchHeaderMax + kMaxCommandsPerReply * kOutcomeItemMax, 2924u);
}

// The acknowledgement's fixed fields encoded at their maximum, plus fault_ack
// by nanopb's conservative size (a callback field: counted, not encoded).
TEST(ProtocolLimits, ReplyHeaderMax)
{
    ubisum_device_protocol_v1_Reply reply = ubisum_device_protocol_v1_Reply_init_zero;
    reply.has_v = true;
    reply.v = UINT32_MAX;
    reply.has_device_id = true;
    reply.device_id.size = sizeof(reply.device_id.bytes);
    std::memset(reply.device_id.bytes, 0xFF, sizeof(reply.device_id.bytes));
    reply.has_batch_digest = true;
    reply.batch_digest.size = sizeof(reply.batch_digest.bytes);
    std::memset(reply.batch_digest.bytes, 0xFF, sizeof(reply.batch_digest.bytes));
    reply.has_ack_batch = true;
    reply.ack_batch = UINT32_MAX;
    reply.has_server_time_unix_s = true;
    reply.server_time_unix_s = -1;  // A negative int64 takes the longest varint, ten bytes.

    EXPECT_EQ(encodedSize(ubisum_device_protocol_v1_Reply_fields, &reply) + kFaultAckInReplyMax, kReplyHeaderMax);
}

// A refusal and a deferral carry no fault_ack: both stay below the acknowledgement's maximum.
TEST(ProtocolLimits, RefusalAndDeferralAreSmaller)
{
    ubisum_device_protocol_v1_Reply reply = ubisum_device_protocol_v1_Reply_init_zero;
    reply.has_v = true;
    reply.v = UINT32_MAX;
    reply.has_device_id = true;
    reply.device_id.size = sizeof(reply.device_id.bytes);
    reply.has_batch_digest = true;
    reply.batch_digest.size = sizeof(reply.batch_digest.bytes);
    reply.has_server_time_unix_s = true;
    reply.server_time_unix_s = -1;
    reply.has_refused_batch = true;
    reply.refused_batch = UINT32_MAX;
    reply.has_refusal_reason = true;
    reply.refusal_reason = _ubisum_device_protocol_v1_BatchRefusalReason_MAX;
    reply.has_deferred_batch = true;
    reply.deferred_batch = UINT32_MAX;
    reply.has_retry_after_s = true;
    reply.retry_after_s = UINT32_MAX;

    EXPECT_LT(encodedSize(ubisum_device_protocol_v1_Reply_fields, &reply), kReplyHeaderMax);
}
