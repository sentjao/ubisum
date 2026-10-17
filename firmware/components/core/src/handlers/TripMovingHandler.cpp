#include "TripMovingHandler.h"
#include "../Rules.h"

namespace ubisum::handlers {

void TripMovingHandler::onMotionStarted(Ctx& c) const {
    c.ignore();
}

// Note 7.
void TripMovingHandler::onMotionStopped(Ctx& c) const {
    c.st().motionStoppedUs = c.now();
    c.setMovement(Movement::Stopped);
    c.cancel(TimerType::TripRecheck);
    c.arm(TimerType::Autosleep, c.config().autoSleepDelayUs);
}

// Note 20: a key check on the move. The start of the movement is kept, so
// such an incident is never short.
void TripMovingHandler::onTripRecheck(Ctx& c) const {
    c.go(State::Check, Movement::Moving, StateReason::TripRecheck);
}

void TripMovingHandler::onAutosleep(Ctx& c) const {
    c.ignore();  // Not armed while moving.
}

} // namespace ubisum::handlers
