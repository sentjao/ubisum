#include "Cells.h"
#include "../Rules.h"

namespace ubisum::handlers {

void ignore(Ctx& c, const Event& /*e*/) {
    c.ignore();
}

void tamperA(Ctx& c, const Event& /*e*/) {
    onTamper(c, Antenna::A);
}

void tamperB(Ctx& c, const Event& /*e*/) {
    onTamper(c, Antenna::B);
}

void batteryReserve(Ctx& c, const Event& /*e*/) {
    onBatteryReserve(c);
}

void stolen(Ctx& c, const Event& e) {
    onStolen(c, e.cmdSeq());
}

void ackCommand(Ctx& c, const Event& e) {
    ackWithoutAction(c, e.cmdSeq());
}

void setConfig(Ctx& c, const Event& e) {
    onSetConfig(c, e.cmdSeq());
}

void refuseOtaBusy(Ctx& c, const Event& e) {
    nackBusy(c, e.cmdSeq());
}

// Guard and Incident: HEARTBEAT, a session, and the next one a full interval
// from now -- from handling, not from the transmission or the cloud's answer
// (table document, draft 3, section 9.3). It carries the position at handling.
// In an incident after the ladder, HEARTBEAT is the incident's transmission.
void sendHeartbeat(Ctx& c, const Event& /*e*/) {
    c.enqueue(c.item(MessageType::Heartbeat));
    c.session();
    c.arm(TimerType::Heartbeat, c.heartbeatIntervalUs());
}

// Check, Trip, Service: no radio. consume() has already taken the entry and
// nothing re-arms it: "postponed" is "not armed". The entry into Guard or
// Incident arms it for now (Ctx::armHeartbeatOnEntry). The event is handled,
// not ignored, so IgnoredEvents does not grow.
void deferHeartbeat(Ctx& /*c*/, const Event& /*e*/) {}

// Guard, Trip/Stopped and Service: every start is a check, a traffic light
// included (notes 2, 4, 6). A new movement starts now.
void startCheck(Ctx& c, const Event& /*e*/) {
    markMotionStart(c);
    c.go(State::Check, Movement::Moving, StateReason::Motion);
}

// The event is not handled: the position is broken, and any cell would be a
// guess. Counter and an error line; the invariant tests check it never happens.
void invalidPair(Ctx& c, const Event& /*e*/) {
    c.count(Counter::MachineProgramError);
    c.logError("invalid (state, movement) pair; event dropped");
}

} // namespace ubisum::handlers
