#include "Cells.h"

namespace ubisum::handlers {

// Note 1: Guard, HELLO with the state. HelloReason::Binding lets the cloud
// tell a binding from a reboot (open question 13); no reset reason.
void bind(Ctx& c, const Event& /*e*/) {
    c.go(State::Guard, Movement::Stopped, StateReason::Bound);
    OutboxItem hello = c.item(MessageType::Hello);
    hello.helloReason = HelloReason::Binding;
    c.enqueue(hello);
    c.session();
}

} // namespace ubisum::handlers
