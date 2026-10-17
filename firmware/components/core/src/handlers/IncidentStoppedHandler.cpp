#include "IncidentStoppedHandler.h"
#include "../Rules.h"

namespace ubisum::handlers {

// Note 5.
void IncidentStoppedHandler::onMotionStarted(Ctx& c) const {
    incidentMotionStarted(c);
}

void IncidentStoppedHandler::onMotionStopped(Ctx& c) const {
    c.ignore();
}

// Note 8: a minute stopped. Sensor profile Guard from now on (finding N12);
// the ladder is not touched: only IncidentTx changes the step (finding N7).
void IncidentStoppedHandler::onStill(Ctx& c) const {
    c.setMovement(Movement::Stopped1Min);
}

void IncidentStoppedHandler::onMovementConfirm(Ctx& c) const {
    c.ignore();  // The stop cancelled it.
}

} // namespace ubisum::handlers
