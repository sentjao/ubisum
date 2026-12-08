#include "protocol/reply/ReplyHeaderCheck.h"
#include <algorithm>

namespace ubisum::reply {

namespace {

constexpr size_t kBindingSize = 16;

template <typename Bytes>
bool equals(const Bytes& received, const std::array<uint8_t, kBindingSize>& expected)
{
    return received.size == kBindingSize && std::equal(expected.begin(), expected.end(), received.bytes);
}

} // namespace

std::expected<ReplyKind, ubisum_device_protocol_v1_ReplyFaultReason> ReplyHeaderCheck::shape(const ubisum_device_protocol_v1_Reply& header)
{
    constexpr auto kInvalid = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_INVALID_HEADER;
    // Longer than 16 bytes never gets here: it does not fit its buffer, a broken frame.
    if (!header.has_device_id || header.device_id.size != kBindingSize)
        return std::unexpected(kInvalid);
    if (!header.has_batch_digest || header.batch_digest.size != kBindingSize)
        return std::unexpected(kInvalid);
    if (header.has_deferred_batch)
        return std::unexpected(kInvalid);
    if (header.has_ack_batch == header.has_refused_batch)
        return std::unexpected(kInvalid);
    if (header.has_refusal_reason != header.has_refused_batch)
        return std::unexpected(kInvalid);
    return header.has_ack_batch ? ReplyKind::Acknowledgement : ReplyKind::Refusal;
}

std::optional<ubisum_device_protocol_v1_ReplyFaultReason> ReplyHeaderCheck::binding(const ubisum_device_protocol_v1_Reply& header,
                                                                                    ReplyKind kind, const SentBatch& sent)
{
    if (!equals(header.device_id, sent.deviceId))
        return ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_DEVICE_ID_MISMATCH;
    const uint32_t batchId = kind == ReplyKind::Acknowledgement ? header.ack_batch : header.refused_batch;
    if (batchId != sent.batchId)
        return ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_BATCH_MISMATCH;
    if (!equals(header.batch_digest, sent.digest.bytes))
        return ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_DIGEST_MISMATCH;
    return std::nullopt;
}

} // namespace ubisum::reply
