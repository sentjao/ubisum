#include "IncidentMovingHandler.h"
#include "../Rules.h"

namespace ubisum::handlers {

void IncidentMovingHandler::onMotionStarted(Ctx& c) const {
    c.ignore();
}

// Note 8: short movement closes it; otherwise a stopped incident.
void IncidentMovingHandler::onMotionStopped(Ctx& c) const {
    incidentMotionStopped(c);
}

void IncidentMovingHandler::onStill(Ctx& c) const {
    c.ignore();  // Not armed while moving.
}

// Note 32: the movement became long enough; written into the snapshot.
void IncidentMovingHandler::onMovementConfirm(Ctx& c) const {
    c.st().movementConfirmed = true;
}

} // namespace ubisum::handlers
