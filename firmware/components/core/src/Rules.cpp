#include "Rules.h"
#include "core/loop/LoopConfig.h"

namespace ubisum {

namespace {

bool hasTamper(StateReasons r) {
    return r.has(StateReason::TamperA) || r.has(StateReason::TamperB);
}

StateReason keyReason(KeyKind kind) {
    return kind == KeyKind::Phone ? StateReason::Phone : StateReason::Token;
}

// Spec 5.2, section 4.3 (b): all four conditions of a short movement.
bool isShortMovement(const Ctx& c, StateReasons reasons, bool movementConfirmed) {
    const MachineFields& f = c.st();
    return reasons.allNoKeyClass()
        && f.motionStartValid
        && !movementConfirmed
        && f.motionStoppedUs >= f.motionStartedUs
        && f.motionStoppedUs - f.motionStartedUs < c.config().consistentMovementUs;
}

uint32_t movementDurationMs(const Ctx& c) {
    const MachineFields& f = c.st();
    return static_cast<uint32_t>((f.motionStoppedUs - f.motionStartedUs) / 1000ULL);
}

void rememberKey(Ctx& c, const AuthResult& a) {
    MachineFields& f = c.st();
    f.keyKind = a.kind;
    f.keyId = a.keyId;
    f.lastKeyConfirmedUs = c.now();
    f.lastKeyConfirmedValid = true;
}

} // namespace

// --- Any state ---

void onTamper(Ctx& c, Antenna antenna) {
    const StateReason reason = antenna == Antenna::A ? StateReason::TamperA : StateReason::TamperB;
    if (c.pos().state == State::Incident) {
        if (c.pos().reasons.has(reason)) {
            // The same antenna again: no message, no session (finding 5).
            c.count(Counter::RepeatedTamper);
            c.ignore();
            return;
        }
        c.addReason(reason);
    } else {
        enterIncident(c, StateReasons::of(reason), reason, sourceMovement(c));
    }
    OutboxItem t = c.item(MessageType::Tamper);
    t.antenna = antenna;
    c.enqueue(t);  // The outbox gives TAMPER the highest priority.
    c.session();
}

void onStolen(Ctx& c, CmdSeq seq) {
    c.acceptCommand(seq);
    c.ack(seq);
    if (c.pos().state == State::Incident) {
        c.addReason(StateReason::Stolen);
        // The owner may follow the bike with the token: a key must not close
        // the incident any more, so the search stops.
        c.stopKeySearch();
    } else {
        enterIncident(c, StateReasons::of(StateReason::Stolen), StateReason::Stolen, sourceMovement(c));
    }
}

void onBatteryReserve(Ctx& c) {
    // State, movement and reasons do not change: a freeze.
    c.stopKeySearch();
    c.abortUpdate();
    c.cancelAllTimers();  // Heartbeat included.
    c.setPowerMode(PowerMode::Depleted);
    c.st().depletedCause = DepletedCause::Reserve;
    c.logInfo("battery reserve: depleted");
    if (c.pos().state == State::Setup) return;  // Not registered yet: no message.
    c.enqueue(c.item(MessageType::BatteryDead));
    c.session();
}

// --- Commands ---

void ackWithoutAction(Ctx& c, CmdSeq seq) {
    c.acceptCommand(seq);
    c.ack(seq);
}

void onSetConfig(Ctx& c, CmdSeq seq) {
    c.acceptCommand(seq);
    if (c.applyTrial(seq))
        c.ack(seq);
    else
        c.nack(seq, NackReason::InvalidConfig);
}

// 0 leaves no time for the update; a limit that reaches the Service awake
// limit would be cut by it. Either is an error in the command itself.
bool isValidUpdateLimit(uint64_t limitUs) {
    return limitUs != 0 && limitUs < kMaxAwakeServiceUs;
}

// An error in the command itself is named before being busy, whatever the
// state: the server learns of a bad setting at once instead of offering the
// same command again.
void refuseUpdate(Ctx& c, CmdSeq seq) {
    c.acceptCommand(seq);
    if (!isValidUpdateLimit(c.updateLimitUs(seq)))
    {
        c.nack(seq, NackReason::InvalidLimit);
        return;
    }
    c.nack(seq, NackReason::Busy);
}

// --- Movement ---

void markMotionStart(Ctx& c) {
    c.st().motionStartedUs = c.now();
    c.st().motionStartValid = true;
}

Movement sourceMovement(const Ctx& c) {
    switch (c.pos().state) {
        case State::Check:
        case State::Trip:
            return c.pos().movement;
        case State::Setup:
        case State::Guard:
        case State::Incident:
        case State::Service:
            break;
    }
    return Movement::Stopped;
}

// --- Check ---

void checkEndedWithoutKey(Ctx& c, StateReason reason) {
    const StateReasons reasons = StateReasons::of(reason);
    if (c.isMoving()) {
        enterIncident(c, reasons, reason, Movement::Moving);
        return;
    }

    // Stopped: the first stop has already happened.
    if (!isShortMovement(c, reasons, false)) {
        enterIncident(c, reasons, reason, Movement::Stopped, true);
        return;
    }

    // Short: INCIDENT_START and INCIDENT_CLOSED in one transition; without
    // network they leave as one batch and the cloud does not notify.
    OutboxItem start = c.item(MessageType::IncidentStart);
    start.incidentId = c.takeIncidentNumber();
    start.seq = start.incidentId;
    start.reasons = reasons;
    start.primaryReason = reason;
    start.movementConfirmed = false;
    start.keySeenAgoS = c.keySeenAgoS();

    OutboxItem closed = c.item(MessageType::IncidentClosed);
    closed.incidentId = start.incidentId;
    closed.closeReason = StateReason::ShortMovement;
    closed.movementDurationMs = movementDurationMs(c);

    c.go(State::Guard, Movement::Stopped, StateReason::ShortMovement);
    c.enqueue(start);
    c.enqueue(closed);
    c.count(Counter::ShortIncidents);
    c.session();
}

void checkFoundKey(Ctx& c, const AuthResult& a) {
    rememberKey(c, a);
    c.count(a.kind == KeyKind::Phone ? Counter::ChecksByPhone : Counter::ChecksByToken);
    // The movement carries over from Check (finding 26). No radio in Trip.
    c.go(State::Trip, c.pos().movement, keyReason(a.kind));
}

// --- Incident ---

void enterIncident(Ctx& c, StateReasons reasons, StateReason primary, Movement m,
                   bool confirmedIfStopped) {
    c.go(State::Incident, m, reasons, primary, confirmedIfStopped);
}

void rearmIncidentTimers(Ctx& c) {
    if (c.isMoving()) {
        if (auto d = c.gnssDelayUs()) c.arm(TimerType::Gnss, *d); else c.cancel(TimerType::Gnss);
    } else {
        c.cancel(TimerType::Gnss);
    }
    if (auto d = c.incidentTxDelayUs(c.st().incidentTxStep)) c.arm(TimerType::IncidentTx, *d);
    else c.cancel(TimerType::IncidentTx);
}

void incidentMotionStarted(Ctx& c) {
    MachineFields& f = c.st();
    markMotionStart(c);
    c.setMovement(Movement::Moving);
    c.cancel(TimerType::Still);
    f.incidentTxStep = 0;
    rearmIncidentTimers(c);
    c.session();  // Any movement in an incident: a session at once.
    if (!f.movementConfirmed)
        c.arm(TimerType::MovementConfirm, c.config().consistentMovementUs);
    // Spec 5.2, section 4.3 (a): the key is searched only on a start, and
    // never after STOLEN.
    if (!c.pos().reasons.has(StateReason::Stolen) && f.authOp == 0) c.startKeySearch();
}

void incidentMotionStopped(Ctx& c) {
    MachineFields& f = c.st();
    f.motionStoppedUs = c.now();

    if (isShortMovement(c, c.pos().reasons, f.movementConfirmed)) {
        OutboxItem closed = c.item(MessageType::IncidentClosed);
        closed.closeReason = StateReason::ShortMovement;
        closed.movementDurationMs = movementDurationMs(c);
        c.go(State::Guard, Movement::Stopped, StateReason::ShortMovement);
        c.enqueue(closed);
        c.count(Counter::ShortIncidents);
        c.session();
        return;
    }

    // Not the first stop any more: a later short jerk does not close it.
    f.movementConfirmed = true;
    c.setMovement(Movement::Stopped);
    c.cancel(TimerType::MovementConfirm);
    c.arm(TimerType::Still, kStillUs);
    f.incidentTxStep = 0;  // Step 0 of the ladder: at once, with the stop point.
    rearmIncidentTimers(c);
    // A key search in progress is not interrupted: CheckLimit bounds it.
}

void incidentGnss(Ctx& c) {
    if (!c.isMoving()) {
        c.ignore();  // Not armed when stopped; cannot normally happen.
        return;
    }
    c.requestTrackPoint();
    if (auto d = c.gnssDelayUs()) c.arm(TimerType::Gnss, *d);
}

void incidentTx(Ctx& c) {
    MachineFields& f = c.st();
    if (!c.isMoving()) {
        // The bike stands still: one point, at the stop (step 0); every later
        // step sends the same position. The radio arbiter takes the point
        // before the session.
        if (f.incidentTxStep == 0) c.requestTrackPoint();
        // One writer of the ladder step: this timer (finding N7). The next
        // step is armed when the timer fires, not after the transmission.
        if (f.incidentTxStep < UINT8_MAX) ++f.incidentTxStep;
    }
    c.session();
    if (auto d = c.incidentTxDelayUs(f.incidentTxStep)) c.arm(TimerType::IncidentTx, *d);
    // After the last step only Heartbeat transmits.
}

void incidentSearchEnded(Ctx& c) {
    c.stopKeySearch();
    c.count(Counter::KeySearchStopped);
    // The incident goes on unchanged; no new search until the next start.
}

void closeIncidentByKey(Ctx& c, const AuthResult& a) {
    const bool tamper = hasTamper(c.pos().reasons);
    const Movement m = c.isMoving() ? Movement::Moving : Movement::Stopped;
    const StateReason reason = keyReason(a.kind);

    OutboxItem closed = c.item(MessageType::IncidentClosed);
    closed.closeReason = reason;
    closed.keyKind = a.kind;
    closed.keyId = a.keyId;

    rememberKey(c, a);
    c.go(State::Trip, m, reason);
    if (tamper) c.retireLoops();
    c.enqueue(closed);
    c.count(Counter::IncidentsClosedByKey);
    c.session();  // INCIDENT_CLOSED leaves at once, even in Trip (finding N3).
}

void closeIncidentByOwner(Ctx& c, CmdSeq seq) {
    const bool tamper = hasTamper(c.pos().reasons);
    const bool moving = c.isMoving();

    OutboxItem closed = c.item(MessageType::IncidentClosed);
    closed.closeReason = StateReason::ClosedByOwner;

    // Moving: Check looks for a key again; none found - a new incident.
    if (moving)
        c.go(State::Check, Movement::Moving, StateReason::ClosedByOwner);
    else
        c.go(State::Guard, Movement::Stopped, StateReason::ClosedByOwner);
    if (tamper) c.retireLoops();
    c.enqueue(closed);
    c.acceptCommand(seq);
    c.ack(seq);
    c.count(Counter::IncidentsClosedByOwner);
    c.session();
}

// --- Restore ---

namespace {

enum class RestoreReason : uint8_t {
    Reset,      // Power-on or reset.
    Recovered,  // Leaving Depleted (note 17).
};

// The restore table itself. False: not registered -- no messages.
bool restorePosition(Ctx& c, RestoreReason reason) {
    MachineFields& f = c.st();
    // Nothing of the movement, the trip or operations survives.
    f.motionStartValid = false;
    f.authOp = 0;
    f.otaActive = false;
    f.keyKind = KeyKind::None;
    f.keyId = 0;
    f.depletedCause = DepletedCause::None;

    const Position p = c.pos();
    switch (p.state) {
        case State::Setup:
            // Not registered: no messages. The snapshot is written if it
            // was not there (commit() compares).
            c.restoreInto(State::Setup, Movement::Stopped,
                          StateReasons::of(StateReason::Unbound), StateReason::Unbound);
            return false;

        case State::Incident: {
            // The same reasons, number and movementConfirmed; a repeated
            // INCIDENT_START is harmless (finding 14). Movement is not known:
            // Moving / Stopped -> Stopped with Still (finding 9 + 21).
            // Known and accepted (16.10): a reset in the first seconds of an
            // incident movement may later let a short stop close it; the cost
            // is one more Check before the alarm, not a lost theft.
            const Movement m = p.movement == Movement::Stopped1Min ? Movement::Stopped1Min
                                                                   : Movement::Stopped;
            c.restoreInto(State::Incident, m, p.reasons, p.primaryReason);
            break;
        }

        case State::Guard:
        case State::Check:
        case State::Trip:
        case State::Service: {
            // A trip, a check and an update lose their meaning after a reset
            // or a discharge (K8).
            const StateReason r = reason == RestoreReason::Reset ? StateReason::Boot : StateReason::Charged;
            c.restoreInto(State::Guard, Movement::Stopped, StateReasons::of(r), r);
            break;
        }
    }
    return true;
}

} // namespace

// HELLO in an incident is "a reboot in the middle of an incident".
void restoreAfterReset(Ctx& c, ResetReason resetReason) {
    const DepletedCause wasDepleted = c.st().depletedCause;
    if (!restorePosition(c, RestoreReason::Reset))
        return;

    OutboxItem hello = c.item(MessageType::Hello);
    hello.helloReason = HelloReason::Reset;
    hello.resetReason = resetReason;
    hello.depletedCause = wasDepleted;
    c.enqueue(hello);
    c.session();
}

void restoreAfterDepleted(Ctx& c) {
    const DepletedCause wasDepleted = c.st().depletedCause;
    if (!restorePosition(c, RestoreReason::Recovered))
        return;

    OutboxItem hello = c.item(MessageType::Hello);
    hello.helloReason = HelloReason::Recovered;
    hello.depletedCause = wasDepleted;
    c.enqueue(hello);
    c.session();
}

} // namespace ubisum
