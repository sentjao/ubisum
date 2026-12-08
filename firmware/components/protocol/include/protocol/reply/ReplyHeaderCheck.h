#pragma once
#include "protocol.pb.h"
#include "protocol/reply/SentBatch.h"
#include <expected>
#include <optional>

namespace ubisum::reply {

// What a reply whose header holds is.
enum class ReplyKind : uint8_t {
    Acknowledgement,
    Refusal,
};

// The reply's header, after the frame has been walked whole: first its shape
// (class 3, InvalidHeader), then the binding against the batch sent (class 2).
class ReplyHeaderCheck {
public:
    // The shape: device_id and batch_digest present and 16 bytes; exactly one
    // of ack_batch and refused_batch; refusal_reason set exactly with
    // refused_batch. A deferral is InvalidHeader in this firmware: its
    // handling is not in yet, and the backend sends none until it is.
    static std::expected<ReplyKind, ubisum_device_protocol_v1_ReplyFaultReason> shape(const ubisum_device_protocol_v1_Reply& header);

    // The binding, for a header whose shape holds: device_id, the batch
    // number and batch_digest are the batch's. Nothing when it holds.
    static std::optional<ubisum_device_protocol_v1_ReplyFaultReason> binding(const ubisum_device_protocol_v1_Reply& header,
                                                                             ReplyKind kind, const SentBatch& sent);
};

} // namespace ubisum::reply
