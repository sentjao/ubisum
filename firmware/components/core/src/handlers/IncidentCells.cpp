#include "Cells.h"
#include "../Rules.h"

namespace ubisum::handlers {

// The shared rules of Rules.cpp have the same names as some cells here; they
// are called fully qualified.

// Note 5: not a transition; the incident, its number and its reasons go on.
void incidentMotionStarted(Ctx& c, const Event& /*e*/) {
    ::ubisum::incidentMotionStarted(c);
}

// Note 8: a short movement closes the incident (a transition); otherwise the
// incident goes on stopped.
void incidentMotionStopped(Ctx& c, const Event& /*e*/) {
    ::ubisum::incidentMotionStopped(c);
}

// Note 8: a minute stopped. Sensor profile Guard from now on (finding N12);
// the ladder is not touched: only IncidentTx changes the step (finding N7).
void markStillOneMinute(Ctx& c, const Event& /*e*/) {
    c.setMovement(Movement::Stopped1Min);
}

// Note 32: the movement became long enough; written into the snapshot.
void confirmMovement(Ctx& c, const Event& /*e*/) {
    c.st().movementConfirmed = true;
}

// Note 10: the key search in an incident gives up (limit or "cannot check").
void incidentSearchEnded(Ctx& c, const Event& /*e*/) {
    ::ubisum::incidentSearchEnded(c);
}

// Note 24.
void incidentTrackPoint(Ctx& c, const Event& /*e*/) {
    incidentGnss(c);
}

// Note 24.
void incidentTransmit(Ctx& c, const Event& /*e*/) {
    incidentTx(c);
}

// Note 10: only while a search runs (a stale answer never gets here).
void closeIncidentByKey(Ctx& c, const Event& e) {
    ::ubisum::closeIncidentByKey(c, e.auth());
}

namespace {

// A close command for another incident is a late repeat: ACK without action,
// with the current number.
bool namesAnotherIncident(const Ctx& c, const Event& e) {
    return e.incidentId() != c.st().incidentId;
}

} // namespace

// The owner closes the incident from the app. The number is checked first.
// A declared theft is not closed this way -- only the owner's CLOSE_STOLEN
// closes it -- and the refusal changes nothing: movement, ladder, timers, no
// key search.
void closeIncidentOnCommand(Ctx& c, const Event& e) {
    const CmdSeq seq = e.cmdSeq();
    if (namesAnotherIncident(c, e))
    {
        ::ubisum::ackWithoutAction(c, seq);
        return;
    }
    if (c.pos().reasons.has(StateReason::Stolen))
    {
        c.acceptCommand(seq);
        c.nack(seq, NackReason::Stolen);
        return;
    }
    ::ubisum::closeIncidentByOwner(c, seq);
}

// A declared theft is closed only this way, from the web or the
// administrator's page: after the number check, whatever the reasons.
void closeStolenIncident(Ctx& c, const Event& e) {
    const CmdSeq seq = e.cmdSeq();
    if (namesAnotherIncident(c, e))
    {
        ::ubisum::ackWithoutAction(c, seq);
        return;
    }
    ::ubisum::closeIncidentByOwner(c, seq);
}

} // namespace ubisum::handlers
