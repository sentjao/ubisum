#pragma once
#include "core/Interface.h"
#include "core/commands/ICommandIntake.h"
#include <cstdint>

namespace ubisum {

// The server's reply, applied by a line of the loop's pass. Implemented by the
// protocol, which reads the reply, decides from its verdict what to apply, and
// applies it in order: the clock, the batch acknowledgement, the fault
// acknowledgement, then the commands. The transport only fills the receive
// buffer and rings the loop.
//
// The loop hands its command processor in with each call: the processor lives
// with the loop, and the delivery is built before both.
class IReplyDelivery : Interface {
public:
    virtual ~IReplyDelivery() = default;

    // Once a pass, on the loop task, after the timer lay-out and before the
    // forced plan and the ports. A complete reply and an idle processor: apply
    // it, ending with commands.begin(). Otherwise nothing. Returns at once.
    virtual void step(uint64_t nowUs, ICommandIntake& commands) = 0;
};

} // namespace ubisum
