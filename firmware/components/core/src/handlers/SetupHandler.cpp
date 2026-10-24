#include "SetupHandler.h"
#include "../Rules.h"

namespace ubisum::handlers {

void SetupHandler::handle(Ctx& c, const Event& e) const {
    switch (e.type()) {
        case EventType::BindingComplete: {
            // Note 1: Guard, HELLO with the state. Not a reset: ResetReason::None
            // lets the cloud tell a binding from a reboot (open question 13).
            c.go(State::Guard, Movement::Stopped, StateReason::Bound);
            OutboxItem hello = c.item(MessageType::Hello);
            hello.resetReason = ResetReason::None;
            c.enqueue(hello);
            c.session();
            break;
        }
        case EventType::BatteryReserve:
            onBatteryReserve(c);  // Note 16: without a message.
            break;

        case EventType::TamperA:  // Note 12: the loops are being installed.
        case EventType::TamperB:
        case EventType::MotionStarted:
        case EventType::MotionStopped:
        case EventType::MovementAllowed:
        case EventType::MovementUnverifiable:
        case EventType::Timer:
        case EventType::BatteryLow:
        case EventType::BatteryRecovered:
        case EventType::OtaFinished:
        case EventType::ExternalPowerConnected:
        case EventType::ExternalPowerDisconnected:
        case EventType::CmdStolen:  // Note 25: the cloud does not talk to it.
        case EventType::CmdCloseIncident:
        case EventType::CmdSetConfig:
        case EventType::CmdOta:
        case EventType::CmdPing:
            c.ignore();
            break;
    }
}

} // namespace ubisum::handlers
