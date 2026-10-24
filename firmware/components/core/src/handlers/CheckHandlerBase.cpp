#include "CheckHandlerBase.h"
#include "../Rules.h"

namespace ubisum::handlers {

namespace {

void onTimer(Ctx& c, TimerType t) {
    switch (t) {
        case TimerType::CheckLimit:  // Note 19.
            c.count(Counter::ChecksNoKey);
            checkEndedWithoutKey(c, StateReason::NoKey);
            break;
        case TimerType::Heartbeat:
            onHeartbeat(c);  // Postponed.
            break;
        case TimerType::TripRecheck:
        case TimerType::Autosleep:
        case TimerType::ParkingFix:
        case TimerType::Gnss:
        case TimerType::IncidentTx:
        case TimerType::Still:
        case TimerType::MovementConfirm:
        case TimerType::OtaTimeout:
            c.ignore();
            break;
    }
}

} // namespace

void CheckHandlerBase::handle(Ctx& c, const Event& e) const {
    switch (e.type()) {
        case EventType::MotionStarted:
            onMotionStarted(c);
            break;
        case EventType::MotionStopped:
            onMotionStopped(c);
            break;
        case EventType::MovementAllowed:  // Note 9.
            checkFoundKey(c, e.auth());
            break;
        case EventType::MovementUnverifiable:  // Note 11.
            checkEndedWithoutKey(c, StateReason::Unverifiable);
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
