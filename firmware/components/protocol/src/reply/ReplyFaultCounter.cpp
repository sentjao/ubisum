#include "protocol/reply/ReplyFaultCounter.h"
#include <limits>

namespace ubisum::reply {

ReplyFaultCounter::ReplyFaultCounter(ReplyFaultState& state)
    : state_(state)
{
}

void ReplyFaultCounter::record(ubisum_device_protocol_v1_ReplyFaultReason reason)
{
    if (state_.count < std::numeric_limits<uint32_t>::max())
        ++state_.count;
    state_.lastReason = reason;
}

void ReplyFaultCounter::reset()
{
    state_ = ReplyFaultState{};
}

std::optional<ubisum_device_protocol_v1_ReplyFaultReason> ReplyFaultCounter::lastReason() const
{
    if (state_.count == 0)
        return std::nullopt;
    return state_.lastReason;
}

} // namespace ubisum::reply
