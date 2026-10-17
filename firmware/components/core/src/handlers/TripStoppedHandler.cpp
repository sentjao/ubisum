#include "TripStoppedHandler.h"
#include "../Rules.h"

namespace ubisum::handlers {

// Note 4: every start is a check, a traffic light included.
void TripStoppedHandler::onMotionStarted(Ctx& c) const {
    markMotionStart(c);
    c.go(State::Check, Movement::Moving, StateReason::Motion);
}

void TripStoppedHandler::onMotionStopped(Ctx& c) const {
    c.ignore();
}

void TripStoppedHandler::onTripRecheck(Ctx& c) const {
    c.ignore();  // The stop cancelled it.
}

// Note 21; entry into Guard arms ParkingFix.
void TripStoppedHandler::onAutosleep(Ctx& c) const {
    c.go(State::Guard, Movement::Stopped, StateReason::TripEnded);
}

} // namespace ubisum::handlers
