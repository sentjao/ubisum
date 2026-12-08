#pragma once
#include "protocol.pb.h"
#include <cstdint>
#include <optional>

namespace ubisum::reply {

// The reply-fault counter's state: the faulty signed replies since the last
// fault-free one, and the reason of the last. Kept by the caller where it
// survives the sleeps between sessions (RTC data memory on the board) and
// starts at 0 after a reset.
struct ReplyFaultState {
    uint32_t                                   count      = 0;
    ubisum_device_protocol_v1_ReplyFaultReason lastReason = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_UNSPECIFIED;
};

// Counts every signed reply of class 2 or 3 and every reply with a partial
// fault, a refusal included; reset only by a fault-free signed reply. Class 1
// is never counted: its origin is unknown.
class ReplyFaultCounter {
public:
    explicit ReplyFaultCounter(ReplyFaultState& state);

    // One faulty signed reply, and its reason.
    void record(ubisum_device_protocol_v1_ReplyFaultReason reason);

    // A fault-free signed reply.
    void reset();

    // The batch header's values: the count always, the reason exactly when
    // the count is at least 1.
    uint32_t                                                  count() const { return state_.count; }
    std::optional<ubisum_device_protocol_v1_ReplyFaultReason> lastReason() const;

private:
    ReplyFaultState& state_;
};

} // namespace ubisum::reply
