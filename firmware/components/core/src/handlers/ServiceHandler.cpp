#include "ServiceHandler.h"
#include "../Rules.h"

namespace ubisum::handlers {

namespace {

// OTA_REPORT, Guard OtaFailed, a session at once (findings N3, N11).
void updateFailed(Ctx& c, OtaOutcome outcome) {
    OutboxItem report = c.item(MessageType::OtaReport);
    report.ota = outcome;
    c.go(State::Guard, Movement::Stopped, StateReason::OtaFailed);  // Aborts the update.
    c.enqueue(report);
    c.session();
}

} // namespace

// Note 6: movement, tamper, STOLEN and the battery reserve interrupt the
// update; the old firmware is intact in the other partition.
void ServiceHandler::handle(Ctx& c, const Event& e) const {
    switch (e.type()) {
        case EventType::OtaFinished:  // Note 18.
            c.st().otaActive = false;  // Nothing left to abort.
            if (e.ota() == OtaOutcome::Success)
                c.reboot();  // Self-test and report are the next start.
            else
                updateFailed(c, e.ota());
            break;
        case EventType::MotionStarted:
            markMotionStart(c);
            c.go(State::Check, Movement::Moving, StateReason::Motion);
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
        case EventType::Timer:
            switch (e.timer().type) {
                case TimerType::OtaTimeout:  // Note 33: the service went silent.
                    updateFailed(c, OtaOutcome::Timeout);
                    break;
                case TimerType::Heartbeat:
                    onHeartbeat(c);
                    break;
                case TimerType::CheckLimit:
                case TimerType::TripRecheck:
                case TimerType::Autosleep:
                case TimerType::ParkingFix:
                case TimerType::Gnss:
                case TimerType::IncidentTx:
                case TimerType::Still:
                case TimerType::MovementConfirm:
                    c.ignore();
                    break;
            }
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
        case EventType::CmdOta:  // A new OTA in the middle of an update.
            nackBusy(c, e.cmdSeq());
            break;

        case EventType::BindingComplete:
        case EventType::MotionStopped:
        case EventType::MovementAllowed:
        case EventType::MovementUnverifiable:
        case EventType::BatteryLow:
        case EventType::BatteryRecovered:
        case EventType::ExternalPowerConnected:
        case EventType::ExternalPowerDisconnected:
            c.ignore();
            break;
    }
}

} // namespace ubisum::handlers
