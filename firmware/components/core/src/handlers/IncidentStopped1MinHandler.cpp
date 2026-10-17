#include "IncidentStopped1MinHandler.h"
#include "../Rules.h"

namespace ubisum::handlers {

// Note 5.
void IncidentStopped1MinHandler::onMotionStarted(Ctx& c) const {
    incidentMotionStarted(c);
}

void IncidentStopped1MinHandler::onMotionStopped(Ctx& c) const {
    c.ignore();
}

void IncidentStopped1MinHandler::onStill(Ctx& c) const {
    c.ignore();  // Already a minute.
}

void IncidentStopped1MinHandler::onMovementConfirm(Ctx& c) const {
    c.ignore();
}

} // namespace ubisum::handlers
