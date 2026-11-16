#include "core/Diagnostics.h"
#include "core/Event.h"
#include "core/ICommandReply.h"
#include "core/IMotionSensor.h"
#include "core/Outbox.h"
#include "core/ResetReason.h"
#include "core/Snapshot.h"
#include "core/Timers.h"
#include "core/Types.h"

// Names for the log and for test output, and the small rules over the basic
// types. Every switch lists all values, without default.

namespace ubisum {

ReasonClass reasonClass(StateReason r) {
    switch (r) {
        case StateReason::NoKey:
        case StateReason::Unverifiable:
            return ReasonClass::NoKey;
        case StateReason::TamperA:
        case StateReason::TamperB:
            return ReasonClass::Physical;
        case StateReason::Stolen:
            return ReasonClass::Declared;
        case StateReason::Unrestored:
            return ReasonClass::Unknown;
        case StateReason::Unbound:
        case StateReason::Bound:
        case StateReason::Boot:
        case StateReason::TripEnded:
        case StateReason::ShortMovement:
        case StateReason::ClosedByOwner:
        case StateReason::OtaFailed:
        case StateReason::Charged:
        case StateReason::Motion:
        case StateReason::TripRecheck:
        case StateReason::Token:
        case StateReason::Phone:
        case StateReason::OtaCommand:
            return ReasonClass::None;
    }
    return ReasonClass::None;
}

bool StateReasons::allNoKeyClass() const {
    if (empty()) return false;
    for (size_t i = 0; i < kStateReasonCount; ++i) {
        const auto r = static_cast<StateReason>(i);
        if (has(r) && reasonClass(r) != ReasonClass::NoKey) return false;
    }
    return true;
}

bool isAllowed(State s, StateReason r) {
    // Unrestored stands for a reason the snapshot lost, so every state takes
    // it; Incident takes it by its class.
    const bool unrestored = r == StateReason::Unrestored;
    switch (s) {
        case State::Setup:
            return unrestored || r == StateReason::Unbound;
        case State::Guard:
            return unrestored || r == StateReason::Bound || r == StateReason::Boot
                || r == StateReason::TripEnded || r == StateReason::ShortMovement
                || r == StateReason::ClosedByOwner || r == StateReason::OtaFailed
                || r == StateReason::Charged;
        case State::Check:
            return unrestored || r == StateReason::Motion || r == StateReason::TripRecheck
                || r == StateReason::ClosedByOwner;
        case State::Trip:
            return unrestored || r == StateReason::Token || r == StateReason::Phone;
        case State::Incident:
            return reasonClass(r) != ReasonClass::None;
        case State::Service:
            return unrestored || r == StateReason::OtaCommand;
    }
    return false;
}

bool StateReasons::isValidFor(State s) const {
    if (empty()) return false;
    for (size_t i = 0; i < kStateReasonCount; ++i) {
        const auto r = static_cast<StateReason>(i);
        if (has(r) && !isAllowed(s, r))
            return false;
    }
    // Only Incident collects several reasons.
    const bool single = (bits() & (bits() - 1)) == 0;
    return s == State::Incident || single;
}

bool isValidPair(State s, Movement m) {
    switch (s) {
        case State::Setup:
        case State::Guard:
        case State::Service:
            return m == Movement::Stopped;
        case State::Check:
        case State::Trip:
            return m == Movement::Moving || m == Movement::Stopped;
        case State::Incident:
            return true;
    }
    return false;
}

const char* stateName(State s) {
    switch (s) {
        case State::Setup:    return "Setup";
        case State::Guard:    return "Guard";
        case State::Check:    return "Check";
        case State::Trip:     return "Trip";
        case State::Incident: return "Incident";
        case State::Service:  return "Service";
    }
    return "?";
}

const char* movementName(Movement m) {
    switch (m) {
        case Movement::Stopped:     return "Stopped";
        case Movement::Moving:      return "Moving";
        case Movement::Stopped1Min: return "Stopped1Min";
    }
    return "?";
}

const char* powerModeName(PowerMode p) {
    switch (p) {
        case PowerMode::Normal:   return "Normal";
        case PowerMode::Depleted: return "Depleted";
    }
    return "?";
}

const char* keyKindName(KeyKind k) {
    switch (k) {
        case KeyKind::None:  return "None";
        case KeyKind::Token: return "Token";
        case KeyKind::Phone: return "Phone";
    }
    return "?";
}

const char* otaOutcomeName(OtaOutcome o) {
    switch (o) {
        case OtaOutcome::Success:       return "Success";
        case OtaOutcome::Interrupted:   return "Interrupted";
        case OtaOutcome::Error:         return "Error";
        case OtaOutcome::ServerRefused: return "ServerRefused";
        case OtaOutcome::NoProgress:    return "NoProgress";
        case OtaOutcome::Timeout:       return "Timeout";
    }
    return "?";
}

bool operator==(const Event& a, const Event& b) {
    if (a.type() != b.type()) return false;
    switch (a.type()) {
        case EventType::MovementAllowed: {
            const AuthResult& x = a.auth();
            const AuthResult& y = b.auth();
            return x.op == y.op && x.kind == y.kind && x.keyId == y.keyId;
        }
        case EventType::MovementUnverifiable:
            return a.authOp() == b.authOp();
        case EventType::Timer:
            return a.timer().type == b.timer().type;
        case EventType::OtaFinished:
            return a.ota() == b.ota();
        case EventType::CmdStolen:
        case EventType::CmdSetConfig:
        case EventType::CmdOta:
            return a.cmdSeq() == b.cmdSeq();
        case EventType::CmdCloseIncident:
        case EventType::CmdCloseStolen:
            return a.cmdSeq() == b.cmdSeq() && a.incidentId() == b.incidentId();
        case EventType::CmdRefused: {
            const CommandRefusal& x = a.refusal();
            const CommandRefusal& y = b.refusal();
            return a.cmdSeq() == b.cmdSeq() && x.reason == y.reason && x.invalid == y.invalid &&
                   x.field == y.field;
        }
        case EventType::BindingComplete:
        case EventType::MotionStarted:
        case EventType::MotionStopped:
        case EventType::TamperA:
        case EventType::TamperB:
        case EventType::BatteryReserve:
        case EventType::BatteryRecovered:
        case EventType::ExternalPowerConnected:
        case EventType::ExternalPowerDisconnected:
        case EventType::FaultRecorded:
            return true;
    }
    return false;
}

const char* resetReasonName(ResetReason r) {
    switch (r) {
        case ResetReason::PowerOn:       return "PowerOn";
        case ResetReason::DeepSleepWake: return "DeepSleepWake";
        case ResetReason::Panic:         return "Panic";
        case ResetReason::Watchdog:      return "Watchdog";
        case ResetReason::Software:      return "Software";
        case ResetReason::OtaReboot:     return "OtaReboot";
        case ResetReason::ForcedSleep:   return "ForcedSleep";
        case ResetReason::Brownout:      return "Brownout";
        case ResetReason::Other:         return "Other";
    }
    return "?";
}

const char* messageName(MessageType t) {
    switch (t) {
        case MessageType::Hello:          return "Hello";
        case MessageType::Heartbeat:      return "Heartbeat";
        case MessageType::IncidentStart:  return "IncidentStart";
        case MessageType::IncidentClosed: return "IncidentClosed";
        case MessageType::Tamper:         return "Tamper";
        case MessageType::OtaReport:      return "OtaReport";
        case MessageType::BatteryDead:    return "BatteryDead";
        case MessageType::FaultReport:    return "FaultReport";
    }
    return "?";
}

const char* helloReasonName(HelloReason r) {
    switch (r) {
        case HelloReason::Binding:   return "Binding";
        case HelloReason::Reset:     return "Reset";
        case HelloReason::Recovered: return "Recovered";
        case HelloReason::SafeMode:  return "SafeMode";
    }
    return "?";
}

const char* sensorModeName(SensorMode m) {
    switch (m) {
        case SensorMode::Off:       return "Off";
        case SensorMode::WaitStart: return "WaitStart";
        case SensorMode::WaitStop:  return "WaitStop";
    }
    return "?";
}

const char* sensorProfileName(SensorProfile p) {
    switch (p) {
        case SensorProfile::Guard: return "Guard";
        case SensorProfile::Ride:  return "Ride";
    }
    return "?";
}

const char* nackReasonName(NackReason r) {
    switch (r) {
        case NackReason::Busy:          return "Busy";
        case NackReason::InvalidLimit:  return "InvalidLimit";
        case NackReason::LowBattery:    return "LowBattery";
        case NackReason::InvalidConfig:  return "InvalidConfig";
        case NackReason::UnknownCommand: return "UnknownCommand";
        case NackReason::InvalidCommand: return "InvalidCommand";
        case NackReason::Stolen:         return "Stolen";
    }
    return "?";
}

const char* invalidReasonName(InvalidReason r) {
    switch (r) {
        case InvalidReason::FieldMissing:    return "FieldMissing";
        case InvalidReason::FieldOutOfRange: return "FieldOutOfRange";
        case InvalidReason::Undecodable:     return "Undecodable";
    }
    return "?";
}

} // namespace ubisum
