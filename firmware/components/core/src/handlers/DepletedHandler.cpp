#include "DepletedHandler.h"
#include "../Rules.h"

namespace ubisum::handlers {

void DepletedHandler::handle(Ctx& c, const Event& e) const {
    switch (e.type()) {
        case EventType::BatteryRecovered:
            // Note 17: Normal, then the restore table from "not bound".
            c.setPowerMode(PowerMode::Normal);
            restore(c, RestoreCause::Recovered, ResetReason::None);
            break;

        case EventType::CmdStolen:
        case EventType::CmdCloseIncident:
        case EventType::CmdSetConfig:
        case EventType::CmdOta:
        case EventType::CmdPing:
            // Not accepted: no reply, no snapshot, the counter stays; the
            // cloud repeats after recovery (finding N6).
            c.count(Counter::CommandsInDepleted);
            c.ignore();
            break;

        case EventType::BindingComplete:
        case EventType::MotionStarted:
        case EventType::MotionStopped:
        case EventType::MovementAllowed:
        case EventType::MovementUnverifiable:
        case EventType::TamperA:
        case EventType::TamperB:
        case EventType::Timer:
        case EventType::BatteryLow:
        case EventType::BatteryReserve:
        case EventType::OtaFinished:
        case EventType::ExternalPowerConnected:
        case EventType::ExternalPowerDisconnected:
            c.ignore();  // Note 14.
            break;
    }
}

} // namespace ubisum::handlers
