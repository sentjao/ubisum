#include "core/State.h"
#include "core/Event.h"

namespace ubisum {

const char* stateName(State s) {
    switch (s) {
        case State::Setup:    return "SETUP";
        case State::Guard:    return "GUARD";
        case State::Check:    return "CHECK";
        case State::Trip:     return "TRIP";
        case State::Incident: return "INCIDENT";
        case State::Service:  return "SERVICE";
        case State::Sleep:    return "SLEEP";
    }
    return "?";
}

const char* eventName(EventType e) {
    switch (e) {
        case EventType::BindingComplete:  return "BINDING_COMPLETE";
        case EventType::MotionStarted:    return "MOTION_STARTED";
        case EventType::MotionStopped:    return "MOTION_STOPPED";
        case EventType::MovementAllowed:      return "MOVEMENT_ALLOWED";
        case EventType::MovementDenied:       return "MOVEMENT_DENIED";
        case EventType::MovementUnverifiable: return "MOVEMENT_UNVERIFIABLE";
        case EventType::PresenceLost:     return "PRESENCE_LOST";
        case EventType::TamperA:          return "TAMPER_A";
        case EventType::TamperB:          return "TAMPER_B";
        case EventType::Timer:            return "TIMER";
    }
    return "?";
}

} // namespace ubisum
