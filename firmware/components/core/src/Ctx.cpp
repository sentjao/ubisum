#include "Ctx.h"
#include "transitions/StateActions.h"
#include <cassert>

namespace ubisum {

namespace {
constexpr const char* kTag = "sm";
}

Ctx::Ctx(StateMachine& machine, Plan& plan, const Event* event)
    : m_(machine), p_(plan), event_(event),
      now_(machine.services_.clock.nowMonotonicUs()) {}

// --- Queries ---

const MachineConfig& Ctx::config() const { return m_.services_.config.machine(); }

std::optional<uint64_t> Ctx::gnssDelayUs() const {
    return m_.services_.policy.gnssDelayUs(CommContext{pos().state, pos().movement, st().incidentTxStep});
}

std::optional<uint64_t> Ctx::incidentTxDelayUs(uint8_t step) const {
    return m_.services_.policy.incidentTxDelayUs(CommContext{pos().state, pos().movement, step});
}

uint64_t Ctx::heartbeatIntervalUs() const {
    return m_.services_.policy.heartbeatIntervalUs(
        CommContext{pos().state, pos().movement, st().incidentTxStep});
}

bool Ctx::hasOutstandingFaults() const { return m_.services_.faults.hasOutstandingRows(); }
bool Ctx::hasNewDegradingFaults() const { return m_.services_.faults.hasNewDegradingRows(); }

bool Ctx::canUpdate() const { return m_.services_.power.canUpdate(); }
bool Ctx::isOutboxEmpty() const { return m_.services_.outbox.isEmpty(); }
uint64_t Ctx::updateLimitUs(CmdSeq seq) const { return m_.services_.ota.updateLimitUs(seq); }
bool Ctx::applyTrial(CmdSeq seq) { return m_.services_.config.applyTrial(seq); }

uint32_t Ctx::keySeenAgoS() const {
    if (!st().lastKeyConfirmedValid || now_ < st().lastKeyConfirmedUs) return kKeySeenUnknown;
    const uint64_t s = (now_ - st().lastKeyConfirmedUs) / 1'000'000ULL;
    return s >= kKeySeenUnknown ? kKeySeenUnknown - 1 : static_cast<uint32_t>(s);
}

OutboxItem Ctx::item(MessageType type) const {
    OutboxItem i;
    i.type = type;
    i.state = pos().state;
    i.movement = pos().movement;
    i.powerMode = pos().powerMode;
    i.reasons = pos().reasons;
    i.primaryReason = pos().primaryReason;
    i.incidentId = st().incidentId;
    i.depletedCause = st().depletedCause;
    return i;
}

// --- Position ---

void Ctx::go(State to, Movement movement, StateReasons reasons, StateReason primary,
             bool confirmedIfStopped) {
    Position& p = m_.pos_;
    const State from = p.state;
    const Movement fromMovement = p.movement;

    if (to == from)
    {
        refuseSameStateTransition(movement);
        return;
    }

    exitActions(from);
    m_.services_.diagnostics.addTimeInState(from, now_ - st().stateEnteredUs);

    // Reasons are replaced on entry, never cleared on exit (spec 5.2, 9.3).
    p.state = to;
    p.movement = movement;
    p.reasons = reasons;
    p.primaryReason = primary;
    st().stateEnteredUs = now_;

    m_.services_.log.info(kTag, "%s/%s -> %s/%s (%s)",
        stateName(from), movementName(fromMovement),
        stateName(to), movementName(movement), reasonName(primary));

    enterActions(to, from, Entry::Normal, confirmedIfStopped);
}

// A transition into the same state would end and restart what the state
// started on entry -- a new incident number at every traffic light, a new key
// search on every stop. Changing the movement within a state is setMovement().
// A program error: nothing is changed, the cell goes on in the old position;
// the fault row and the tests catch it.
void Ctx::refuseSameStateTransition(Movement movement) {
    recordMachineError(StateMachineErrorKind::TransitionToSameState);
    m_.services_.log.error(kTag, "transition %s/%s -> %s/%s refused: same state",
        stateName(pos().state), movementName(pos().movement),
        stateName(pos().state), movementName(movement));
}

void Ctx::restoreInto(State to, Movement movement, StateReasons reasons, StateReason primary) {
    Position& p = m_.pos_;
    p.state = to;
    p.movement = movement;
    p.reasons = reasons;
    p.primaryReason = primary;
    st().stateEnteredUs = now_;
    m_.services_.log.info(kTag, "restored %s/%s (%s)",
        stateName(to), movementName(movement), reasonName(primary));
    enterActions(to, to, Entry::Restore, false);
}

void Ctx::setMovement(Movement movement) {
    Position& p = m_.pos_;
    if (p.movement == movement) return;
    m_.services_.log.debug(kTag, "%s: %s -> %s", stateName(p.state),
        movementName(p.movement), movementName(movement));
    p.movement = movement;
}

void Ctx::addReason(StateReason r) { m_.pos_.reasons.add(r); }

void Ctx::setPowerMode(PowerMode mode) { m_.pos_.powerMode = mode; }

IncidentId Ctx::takeIncidentNumber() { return m_.services_.outbox.takeSeq(); }

// Spec 5.2, section 9.3: the actions live in the state tables
// (transitions/StateActions.cpp); here only the lookup and the rule common to
// every entry.
void Ctx::exitActions(State from) {
    transitions::exitActionFor(from)(*this);
}

void Ctx::enterActions(State to, State from, Entry entry, bool confirmedIfStopped) {
    transitions::entryActionFor(to)(*this, from, entry, confirmedIfStopped);
    armHeartbeatOnEntry(to, from, entry);
    armFaultReportOnEntry(to, from, entry);
}

// HEARTBEAT has no "postponed" flag (table document, draft 3, section 9.1):
// postponed means the Heartbeat timer is not armed -- its deadline came in
// Check, Trip or Service, where there is no radio, and the cell did not
// re-arm it. The entry only arms; the HEARTBEAT itself is sent by the cell of
// Timer(Heartbeat), in the usual order of the timer port. Asked through
// isArmed(): an arming in this plan counts, a cancel in this plan too.
void Ctx::armHeartbeatOnEntry(State to, State from, Entry entry) {
    if (to == State::Setup || isArmed(TimerType::Heartbeat))
        return;
    if (entry == Entry::Restore || from == State::Setup)
    {
        armHeartbeatAfterHello();
        return;
    }
    if (to == State::Guard || to == State::Incident)
    {
        // Radio is allowed here: the postponed HEARTBEAT goes now. Incident
        // too -- the bike may never come back to Guard (Shlomo, 24.10).
        arm(TimerType::Heartbeat, 0);
    }
    // Check, Trip, Service: a postponed HEARTBEAT stays postponed.
}

// The fault report has no "postponed" flag either (spec change Ch3 10.2,
// 10.3 rule 3): postponed means rows are waiting and FaultReport is not armed
// -- its deadline came in Check, Trip or Service, where there is no radio. An
// ordinary entry into Guard or Incident arms it for now; the report itself is
// sent by the cell of Timer(FaultReport). A restore or a binding arms nothing:
// the rows go along with the HELLO of the same transition.
void Ctx::armFaultReportOnEntry(State to, State from, Entry entry) {
    if (to != State::Guard && to != State::Incident)
        return;
    if (entry == Entry::Restore || from == State::Setup)
        return;
    if (isArmed(TimerType::FaultReport) || !hasOutstandingFaults())
        return;
    arm(TimerType::FaultReport, 0);
}

// A restore (the timer table was lost by a reset or cancelled in Depleted)
// or a binding (never armed in Setup): the HELLO of the same transition is the
// telemetry, so the next HEARTBEAT is a full interval away, not at once.
void Ctx::armHeartbeatAfterHello() {
    arm(TimerType::Heartbeat, heartbeatIntervalUs());
}

// --- Operations ---

void Ctx::startKeySearch() {
    MachineFields& f = st();
    f.authOp = nextId(f.authCounter);
    p_.requestCheck = f.authOp;
    arm(TimerType::CheckLimit, config().keyCheckLimitUs);
}

void Ctx::stopKeySearch() {
    MachineFields& f = st();
    if (f.authOp != 0) {
        if (p_.requestCheck == f.authOp)
            p_.requestCheck = 0;  // Started and stopped in one plan: never sent.
        else
            p_.cancelAuth = f.authOp;
        f.authOp = 0;
    }
    cancel(TimerType::CheckLimit);
}

void Ctx::arm(TimerType type, uint64_t delayUs) {
    p_.removeArm(type);
    if (p_.armCount == Plan::kMaxArms) { overflow(); return; }
    p_.arms[p_.armCount++] = Plan::TimerArm{type, delayUs};
}

void Ctx::cancel(TimerType type) {
    p_.removeArm(type);
    if (m_.services_.timers.isArmed(type))
    {
        p_.cancelTimers |= Plan::bit(type);
    }
}

void Ctx::cancelAllTimers() {
    p_.cancelAllTimers = true;
    p_.cancelTimers = 0;
    p_.armCount = 0;
}

bool Ctx::isArmed(TimerType type) const {
    if (p_.findArm(type) != nullptr) return true;
    if (p_.cancelAllTimers || (p_.cancelTimers & Plan::bit(type)) != 0) return false;
    return m_.services_.timers.isArmed(type);
}

void Ctx::enqueue(const OutboxItem& i) {
    if (p_.messageCount == Plan::kMaxMessages) { overflow(); return; }
    p_.messages[p_.messageCount++] = i;
}

void Ctx::ack(CmdSeq seq) {
    p_.reply = Plan::Reply::Ack;
    p_.replySeq = seq;
}

void Ctx::nack(CmdSeq seq, NackReason reason) {
    nack(seq, CommandRefusal{reason, InvalidReason::Undecodable, 0});
}

void Ctx::nack(CmdSeq seq, const CommandRefusal& refusal) {
    p_.reply = Plan::Reply::Nack;
    p_.replySeq = seq;
    p_.refusal = refusal;
}

void Ctx::startUpdate(CmdSeq seq) {
    p_.startUpdate = true;
    p_.startUpdateSeq = seq;
    st().otaActive = true;
}

void Ctx::abortUpdate() {
    if (!st().otaActive) return;
    p_.abortUpdate = true;
    st().otaActive = false;
}

// --- Diagnostics ---

void Ctx::ignore() {
    count(Counter::IgnoredEvents);
    m_.services_.log.debug(kTag, "ignored %s in %s/%s%s",
        event_ != nullptr ? eventName(event_->type()) : "?",
        stateName(pos().state), movementName(pos().movement),
        pos().powerMode == PowerMode::Depleted ? " (depleted)" : "");
}

void Ctx::count(Counter c) { m_.services_.diagnostics.increment(c); }

void Ctx::recordMachineError(StateMachineErrorKind kind) {
    m_.services_.faultSink.record(FaultKind::StateMachineError, static_cast<uint16_t>(kind));
}

void Ctx::recordContractViolation(ContractViolationKind kind) {
    m_.services_.faultSink.recordContract(kind);
}

void Ctx::logInfo(const char* what) { m_.services_.log.info(kTag, "%s", what); }

void Ctx::logError(const char* what) { m_.services_.log.error(kTag, "%s", what); }

void Ctx::overflow() {
    // A bug: the plan is sized for the heaviest transition. The extra action
    // is dropped; a test checks the heaviest one fits.
    count(Counter::PlanOverflow);
    m_.services_.log.error(kTag, "transition plan overflow");
    assert(false && "transition plan overflow");
}

} // namespace ubisum
