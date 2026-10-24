#include "GuardHandler.h"
#include "../Rules.h"

namespace ubisum::handlers {

namespace {

void onTimer(Ctx& c, TimerType t) {
    switch (t) {
        case TimerType::ParkingFix:
            c.captureParkingPoint();  // Note 22: once per parking.
            break;
        case TimerType::Heartbeat:
            onHeartbeat(c);  // Note 23.
            break;
        case TimerType::CheckLimit:
        case TimerType::TripRecheck:
        case TimerType::Autosleep:
        case TimerType::Gnss:
        case TimerType::IncidentTx:
        case TimerType::Still:
        case TimerType::MovementConfirm:
        case TimerType::OtaTimeout:
            c.ignore();
            break;
    }
}

// Note 30: an update starts only in Guard.
void onOta(Ctx& c, CmdSeq seq) {
    c.acceptCommand(seq);
    const uint64_t limit = c.updateLimitUs(seq);
    if (limit >= c.config().maxAwakeServiceUs) {
        c.nack(seq, NackReason::InvalidLimit);
        return;
    }
    if (!c.canUpdate()) {
        c.nack(seq, NackReason::LowBattery);
        return;
    }
    c.go(State::Service, Movement::Stopped, StateReason::OtaCommand);
    c.ack(seq);
    c.startUpdate(seq);
    c.arm(TimerType::OtaTimeout, limit);
}

} // namespace

void GuardHandler::handle(Ctx& c, const Event& e) const {
    switch (e.type()) {
        case EventType::MotionStarted:  // Note 2.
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
            onTimer(c, e.timer().type);
            break;
        case EventType::CmdStolen:
            onStolen(c, e.cmdSeq());
            break;
        case EventType::CmdCloseIncident:  // Note 27.
        case EventType::CmdPing:
            ackWithoutAction(c, e.cmdSeq());
            break;
        case EventType::CmdSetConfig:
            onSetConfig(c, e.cmdSeq());
            break;
        case EventType::CmdOta:
            onOta(c, e.cmdSeq());
            break;

        case EventType::BindingComplete:
        case EventType::MotionStopped:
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
