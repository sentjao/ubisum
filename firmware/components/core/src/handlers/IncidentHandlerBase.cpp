#include "IncidentHandlerBase.h"
#include "../Rules.h"

namespace ubisum::handlers {

void IncidentHandlerBase::handle(Ctx& c, const Event& e) const {
    switch (e.type()) {
        case EventType::MotionStarted:
            onMotionStarted(c);
            break;
        case EventType::MotionStopped:
            onMotionStopped(c);
            break;
        case EventType::Timer:
            switch (e.timer().type) {
                case TimerType::Still:
                    onStill(c);
                    break;
                case TimerType::MovementConfirm:
                    onMovementConfirm(c);
                    break;
                case TimerType::CheckLimit:  // Note 10: the search gives up.
                    incidentSearchEnded(c);
                    break;
                case TimerType::Gnss:  // Note 24.
                    incidentGnss(c);
                    break;
                case TimerType::IncidentTx:
                    incidentTx(c);
                    break;
                case TimerType::Heartbeat:
                    onHeartbeat(c);
                    break;
                case TimerType::TripRecheck:
                case TimerType::Autosleep:
                case TimerType::ParkingFix:
                case TimerType::OtaTimeout:
                    c.ignore();
                    break;
            }
            break;
        case EventType::MovementAllowed:  // Note 10: only while a search runs.
            closeIncidentByKey(c, e.auth());
            break;
        case EventType::MovementUnverifiable:
            incidentSearchEnded(c);
            break;
        case EventType::TamperA:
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
        case EventType::CmdCloseIncident:  // Note 28.
            closeIncidentByOwner(c, e.cmdSeq());
            break;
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
