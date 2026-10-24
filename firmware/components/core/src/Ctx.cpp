#include "Ctx.h"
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

bool Ctx::canUpdate() const { return m_.services_.power.canUpdate(); }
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

// Spec 5.2, section 9.3, column "on exit".
void Ctx::exitActions(State from) {
    MachineFields& f = st();
    switch (from) {
        case State::Setup:
            break;
        case State::Guard:
            cancel(TimerType::ParkingFix);
            cancelPositioning();  // A fix in progress, if any (finding N18).
            break;
        case State::Check:
            stopKeySearch();
            break;
        case State::Trip:
            cancel(TimerType::TripRecheck);
            cancel(TimerType::Autosleep);
            break;
        case State::Incident:
            cancel(TimerType::Gnss);
            cancel(TimerType::IncidentTx);
            cancel(TimerType::Still);
            cancel(TimerType::MovementConfirm);
            stopKeySearch();
            f.incidentId = 0;
            f.movementConfirmed = false;
            f.incidentTxStep = 0;
            break;
        case State::Service:
            cancel(TimerType::OtaTimeout);
            abortUpdate();
            break;
    }
}

// Spec 5.2, section 9.3, column "on entry". The sensor mode follows the axes
// and is set by commit().
void Ctx::enterActions(State to, State from, Entry entry, bool confirmedIfStopped) {
    MachineFields& f = st();
    const MachineConfig& cfg = config();
    switch (to) {
        case State::Setup:
            break;

        case State::Guard:
            if (f.heartbeatPending) {
                enqueue(item(MessageType::Heartbeat));
                f.heartbeatPending = false;
                session();
            }
            if (entry == Entry::Normal && from == State::Trip)
                arm(TimerType::ParkingFix, cfg.parkingFixDelayUs);
            break;

        case State::Check:
            // Check is always entered moving; the limit is armed once per entry.
            startKeySearch();
            count(Counter::ChecksTotal);
            break;

        case State::Trip:
            if (isMoving())
                arm(TimerType::TripRecheck, cfg.tripRecheckUs);
            else
                arm(TimerType::Autosleep, cfg.autoSleepDelayUs);
            break;

        case State::Incident: {
            if (entry == Entry::Normal) {
                f.incidentId = nextId(f.lastIncidentId);
                if (isMoving()) {
                    // Spec 5.2, section 4.4: set by the fact.
                    const uint64_t elapsed =
                        (f.motionStartValid && now_ >= f.motionStartedUs) ? now_ - f.motionStartedUs : 0;
                    if (elapsed >= cfg.consistentMovementUs) {
                        f.movementConfirmed = true;
                    } else {
                        f.movementConfirmed = false;
                        arm(TimerType::MovementConfirm, cfg.consistentMovementUs - elapsed);
                    }
                } else {
                    f.movementConfirmed = confirmedIfStopped;
                }
            }
            // On restore, the number and movementConfirmed come from the snapshot.

            f.incidentTxStep = 0;  // The ladder starts over (finding N7).
            if (pos().movement == Movement::Stopped) arm(TimerType::Still, kStillUs);

            // A track point on the move; a stopped bike gets its one point
            // with the first step of the ladder (IncidentTx).
            if (isMoving()) {
                if (auto d = gnssDelayUs()) arm(TimerType::Gnss, *d);
            }
            if (auto d = incidentTxDelayUs(f.incidentTxStep)) arm(TimerType::IncidentTx, *d);

            OutboxItem start = item(MessageType::IncidentStart);
            start.movementConfirmed = f.movementConfirmed;
            start.keySeenAgoS = keySeenAgoS();
            enqueue(start);
            session();
            break;
        }

        case State::Service:
            // OtaTimeout is armed by the OTA command together with startUpdate().
            break;
    }

    if (to != State::Setup) armHeartbeatIfNeeded();
}

// Armed on entry into any state but Setup, if not armed (finding N2): after a
// reset the timer table is lost. A full interval from now: whenever the timer
// is lost, a HELLO goes out in the same transition, and HELLO is telemetry.
void Ctx::armHeartbeatIfNeeded() {
    if (!isArmed(TimerType::Heartbeat)) arm(TimerType::Heartbeat, heartbeatIntervalUs());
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
    p_.reply = Plan::Reply::Nack;
    p_.replySeq = seq;
    p_.nackReason = reason;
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
