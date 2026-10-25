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

void heartbeat(Ctx& c, const Event& /*e*/) {
    onHeartbeat(c);
}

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
