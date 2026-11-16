#include "EventKey.h"

namespace ubisum {

namespace {

EventKey timerKey(TimerType t) {
    switch (t) {
        case TimerType::CheckLimit:      return EventKey::TimerCheckLimit;
        case TimerType::TripRecheck:     return EventKey::TimerTripRecheck;
        case TimerType::Autosleep:       return EventKey::TimerAutosleep;
        case TimerType::ParkingFix:      return EventKey::TimerParkingFix;
        case TimerType::Heartbeat:       return EventKey::TimerHeartbeat;
        case TimerType::Gnss:            return EventKey::TimerGnss;
        case TimerType::IncidentTx:      return EventKey::TimerIncidentTx;
        case TimerType::Still:           return EventKey::TimerStill;
        case TimerType::MovementConfirm: return EventKey::TimerMovementConfirm;
        case TimerType::OtaTimeout:      return EventKey::TimerOtaTimeout;
        case TimerType::FaultReport:     return EventKey::TimerFaultReport;
    }
    return EventKey::Count;  // Unreachable: the switch is complete.
}

} // namespace

// Two exhaustive switches, no default: a new event or timer type does not
// compile until it has its key (and then its row in the table).
EventKey keyOf(const Event& e) {
    switch (e.type()) {
        case EventType::BindingComplete:           return EventKey::BindingComplete;
        case EventType::MotionStarted:             return EventKey::MotionStarted;
        case EventType::MotionStopped:             return EventKey::MotionStopped;
        case EventType::MovementAllowed:           return EventKey::MovementAllowed;
        case EventType::MovementUnverifiable:      return EventKey::MovementUnverifiable;
        case EventType::TamperA:                   return EventKey::TamperA;
        case EventType::TamperB:                   return EventKey::TamperB;
        case EventType::Timer:                     return timerKey(e.timer().type);
        case EventType::BatteryReserve:            return EventKey::BatteryReserve;
        case EventType::BatteryRecovered:          return EventKey::BatteryRecovered;
        case EventType::OtaFinished:               return EventKey::OtaFinished;
        case EventType::CmdStolen:                 return EventKey::CmdStolen;
        case EventType::CmdCloseIncident:          return EventKey::CmdCloseIncident;
        case EventType::CmdSetConfig:              return EventKey::CmdSetConfig;
        case EventType::CmdOta:                    return EventKey::CmdOta;
        case EventType::ExternalPowerConnected:    return EventKey::ExternalPowerConnected;
        case EventType::ExternalPowerDisconnected: return EventKey::ExternalPowerDisconnected;
        case EventType::FaultRecorded:             return EventKey::FaultRecorded;
        case EventType::CmdCloseStolen:            return EventKey::CmdCloseStolen;
        case EventType::CmdRefused:                return EventKey::CmdRefused;
    }
    return EventKey::Count;  // Unreachable: the switch is complete.
}

} // namespace ubisum
