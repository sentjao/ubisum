#include "CheckStoppedHandler.h"

namespace ubisum::handlers {

// Note 3: the same movement goes on; its start stays.
void CheckStoppedHandler::onMotionStarted(Ctx& c) const {
    c.setMovement(Movement::Moving);
}

void CheckStoppedHandler::onMotionStopped(Ctx& c) const {
    c.ignore();  // The same value again.
}

} // namespace ubisum::handlers
