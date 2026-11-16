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

void refuseOta(Ctx& c, const Event& e) {
    refuseUpdate(c, e.cmdSeq());
}

// The processor's refusal comes in the command's place: its NACK, and the
// number moves, so one bad command does not hold the ones behind it. The
// position does not change.
void refuseCommand(Ctx& c, const Event& e) {
    const CmdSeq seq = e.cmdSeq();
    c.acceptCommand(seq);
    c.nack(seq, e.refusal());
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

// A fault was recorded (spec change Ch3 10.3, rule 1). Only arming here; the
// report is sent by the cell of Timer(FaultReport). A protection-degrading
// fault no report has carried is due at once -- re-arming moves an armed
// deadline to now. An ordinary one waits for a batch, unless a report is
// already armed. In Check and Trip the deadline then finds no radio and the
// report waits for the entry into Guard or Incident.
void noteFault(Ctx& c, const Event& /*e*/) {
    if (c.hasNewDegradingFaults())
    {
        c.arm(TimerType::FaultReport, 0);
        return;
    }
    if (!c.isArmed(TimerType::FaultReport))
    {
        c.arm(TimerType::FaultReport, c.config().faultReportBatchDelayUs);
    }
}

// Setup: nowhere to send before the binding. The rows wait and go along with
// the HELLO of the binding (Ch3 10.6). Handled, not ignored: a fault in Setup
// is not noise for IgnoredEvents.
void keepFaultsForHello(Ctx& /*c*/, const Event& /*e*/) {}

// Guard and Incident: the report, a session, and the next one not before the
// minimum interval. Nothing to send -- the series is over and the timer is
// not re-armed (Ch3 10.3, rule 2). The content is built by the sending side.
void sendFaultReport(Ctx& c, const Event& /*e*/) {
    if (!c.hasOutstandingFaults())
        return;
    c.enqueue(c.item(MessageType::FaultReport));
    c.session();
    c.arm(TimerType::FaultReport, c.config().faultReportMinIntervalUs);
}

// Check, Trip, Service: no radio. consume() has taken the entry and nothing
// re-arms it: rows waiting + not armed = postponed. The entry into Guard or
// Incident arms it for now (Ctx::armFaultReportOnEntry).
void deferFaultReport(Ctx& /*c*/, const Event& /*e*/) {}

// The event is not handled: the position is broken, and any cell would be a
// guess. A fault row and an error line; the invariant tests check it never
// happens.
void invalidPair(Ctx& c, const Event& /*e*/) {
    c.recordMachineError(StateMachineErrorKind::InvalidAxisPair);
    c.logError("invalid (state, movement) pair; event dropped");
}

} // namespace ubisum::handlers
