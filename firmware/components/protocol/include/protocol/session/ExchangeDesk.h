#pragma once
#include "core/loop/IReplyDelivery.h"
#include "protocol/reply/ReplyDelivery.h"
#include "protocol/session/BatchDesk.h"

namespace ubisum::session {

// The session's line of the loop's pass: the batch asked for is built, then
// the reply posted is applied -- both on the loop task, both only with the
// processor idle.
class ExchangeDesk : public IReplyDelivery {
public:
    ExchangeDesk(BatchDesk& batches, reply::ReplyDelivery& replies) : batches_(batches), replies_(replies) {}

    void step(uint64_t nowUs, ICommandIntake& commands) override
    {
        batches_.step(commands);
        replies_.step(nowUs, commands);
    }

private:
    BatchDesk&            batches_;
    reply::ReplyDelivery& replies_;
};

} // namespace ubisum::session
