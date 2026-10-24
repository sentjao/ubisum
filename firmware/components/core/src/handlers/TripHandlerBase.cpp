#include "TripHandlerBase.h"
#include "../Rules.h"

namespace ubisum::handlers {

void TripHandlerBase::handle(Ctx& c, const Event& e) const {
    switch (e.type()) {
        case EventType::MotionStarted:
            onMotionStarted(c);
            break;
        case EventType::MotionStopped:
            onMotionStopped(c);
            break;
        case EventType::Timer:
            switch (e.timer().type) {
                case TimerType::TripRecheck:
                    onTripRecheck(c);
                    break;
                case TimerType::Autosleep:
                    onAutosleep(c);
                    break;
                case TimerType::Heartbeat:
                    onHeartbeat(c);  // Postponed.
                    break;
                case TimerType::CheckLimit:
                case TimerType::ParkingFix:
                case TimerType::Gnss:
                case TimerType::IncidentTx:
                case TimerType::Still:
                case TimerType::MovementConfirm:
                case TimerType::OtaTimeout:
                    c.ignore();
                    break;
            }
            break;
        case EventType::TamperA:  // Open question 2: an incident until decided.
            onTamper(c, Antenna::A);
            break;
        case EventType::TamperB:
            onTamper(c, Antenna::B);
            break;
        case EventType::BatteryReserve:
            onBatteryReserve(c);
            break;
        case EventType::CmdStolen:
            onStolen(c, e.cmdSeq());
            break;
        case EventType::CmdCloseIncident:
        case EventType::CmdPing:
            ackWithoutAction(c, e.cmdSeq());
            break;
        case EventType::CmdSetConfig:
            onSetConfig(c, e.cmdSeq());
            break;
        case EventType::CmdOta:
            nackBusy(c, e.cmdSeq());
            break;

        case EventType::BindingComplete:
        case EventType::MovementAllowed:
        case EventType::MovementUnverifiable:
        case EventType::BatteryLow:
        case EventType::BatteryRecovered:
        case EventType::OtaFinished:
        case EventType::ExternalPowerConnected:
        case EventType::ExternalPowerDisconnected:
            c.ignore();
            break;
    }
}

} // namespace ubisum::handlers
