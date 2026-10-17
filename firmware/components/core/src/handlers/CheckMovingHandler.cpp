#include "CheckMovingHandler.h"

namespace ubisum::handlers {

// Note 3: while there is no answer, the sensor changes only the movement.

void CheckMovingHandler::onMotionStarted(Ctx& c) const {
    c.ignore();  // The same value again.
}

void CheckMovingHandler::onMotionStopped(Ctx& c) const {
    c.st().motionStoppedUs = c.now();
    c.setMovement(Movement::Stopped);
}

} // namespace ubisum::handlers
