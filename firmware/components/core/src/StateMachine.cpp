#include "core/StateMachine.h"
#include "Ctx.h"
#include "Plan.h"
#include "Rules.h"
#include "Column.h"
#include "EventKey.h"
#include "handlers/CellTable.h"

namespace ubisum {

namespace {
constexpr const char* kTag = "sm";
}

SensorSetting sensorFor(State s, Movement m, PowerMode p) {
    if (p == PowerMode::Depleted || s == State::Setup)
        return {SensorMode::Off, SensorProfile::Guard};

    const SensorMode mode = (m == Movement::Moving) ? SensorMode::WaitStop : SensorMode::WaitStart;
    switch (s) {
        case State::Guard:
        case State::Service:
            return {mode, SensorProfile::Guard};
        case State::Check:
        case State::Trip:
            return {mode, SensorProfile::Ride};
        case State::Incident:
            // A bike parked by the thief: vibration must not restart the
            // ladder and the key search every few minutes (finding N12).
            return {mode, m == Movement::Stopped1Min ? SensorProfile::Guard : SensorProfile::Ride};
        case State::Setup:
            break;
    }
    return {SensorMode::Off, SensorProfile::Guard};
}

StateMachine::StateMachine(const Services& services) : services_(services) {}

void StateMachine::start(const StartInfo& info, const std::optional<MachineSnapshot>& stored) {
    pos_ = Position{};
    f_ = MachineFields{};
    if (stored)
    {
        const MachineSnapshot& n = *stored;
        f_.movementConfirmed = n.movementConfirmed;
        f_.incidentTxStep = n.incidentTxStep;
        f_.depletedCause = n.depletedCause;
        f_.lastCmdSeq = n.lastCmdSeq;
    }
    // A snapshot without a position starts as no snapshot at all.
    const bool hasPosition = stored && stored->position;
    if (hasPosition)
    {
        pos_ = static_cast<const Position&>(*stored->position);
        f_.incidentId = stored->position->incidentId;
    }
    persisted_ = stored;

    if (info.kind == StartKind::DeepSleepWake && hasPosition)
    {
        // The position as it is; the timer table and the retained data
        // survived. Nothing is written or sent: the wake-up causes arrive
        // as events.
        if (auto r = services_.retained.load()) {
            f_.stateEnteredUs = r->stateEnteredUs;
            f_.lastKeyConfirmedUs = r->lastKeyConfirmedUs;
            f_.lastKeyConfirmedValid = r->lastKeyConfirmedValid;
        }
        savedRetained_ = retained();
        sensorApplied_ = sensorFor(pos_.state, pos_.movement, pos_.powerMode);
        services_.log.info(kTag, "woke in %s/%s%s", stateName(pos_.state), movementName(pos_.movement),
            pos_.powerMode == PowerMode::Depleted ? " (depleted)" : "");
        return;
    }

    // Power-on or reset: the timer table and the retained data are lost; the
    // restore table of spec 5.2, section 8, top to bottom, first match.
    savedRetained_.reset();
    sensorApplied_.reset();
    Plan plan;
    Ctx ctx(*this, plan, nullptr);
    f_.stateEnteredUs = ctx.now();

    if (info.brownoutLimitReached) {
        // No attempt to transmit (HLD section 16.3); the position as it is.
        ctx.setPowerMode(PowerMode::Depleted);
        f_.depletedCause = DepletedCause::Brownouts;
        ctx.cancelAllTimers();
        services_.log.warn(kTag, "brownout limit: depleted in %s", stateName(pos_.state));
    } else if (pos_.powerMode == PowerMode::Depleted) {
        ctx.cancelAllTimers();
        services_.log.info(kTag, "still depleted in %s", stateName(pos_.state));
    } else {
        restoreAfterReset(ctx, info.resetReason);
    }
    commit(plan);
}

// A result of a key search that is no longer the current one. Timer notices
// are not judged here: consume() in handle() decides them (H2).
bool StateMachine::isStaleAuthResult(const Event& e) const {
    switch (e.type()) {
        case EventType::MovementAllowed:
        case EventType::MovementUnverifiable:
            return f_.authOp == 0 || e.authOp() != f_.authOp;
        case EventType::BindingComplete:
        case EventType::MotionStarted:
        case EventType::MotionStopped:
        case EventType::TamperA:
        case EventType::TamperB:
        case EventType::Timer:
        case EventType::BatteryReserve:
        case EventType::BatteryRecovered:
        case EventType::OtaFinished:
        case EventType::CmdStolen:
        case EventType::CmdCloseIncident:
        case EventType::CmdSetConfig:
        case EventType::CmdOta:
        case EventType::ExternalPowerConnected:
        case EventType::ExternalPowerDisconnected:
        case EventType::FaultRecorded:
        case EventType::CmdCloseStolen:
        case EventType::CmdRefused:
            return false;
    }
    return false;
}

void StateMachine::handle(const Event& e) {
    Plan plan;
    Ctx ctx(*this, plan, &e);

    // H2: a timer notice consumes its entry first -- in every position and
    // power mode, before any cell is chosen. Without an expired entry the
    // notice is stale (cancelled or re-armed after it was laid out); skipping
    // consume would leave an expired entry that the loop lays out again on
    // every pass and finally drops as StaleTimerEntry.
    if (e.type() == EventType::Timer && !services_.timers.consume(e.timer().type))
    {
        ctx.ignore();
    }
    // In Depleted everything but BatteryRecovered is ignored anyway; its
    // column does that, so the key search check applies to Normal only.
    else if (pos_.powerMode == PowerMode::Normal && isStaleAuthResult(e))
    {
        ctx.ignore();
    }
    else
    {
        dispatch(ctx, e);
    }
    commit(plan);
}

// The cell of the table for the position and the event (table document,
// draft 3, sections 3 and 8). An invalid pair has no column: a bug.
void StateMachine::dispatch(Ctx& ctx, const Event& e) {
    const std::optional<Column> column = columnOf(pos_);
    if (!column)
    {
        handlers::invalidPair(ctx, e);
        return;
    }
    handlers::cellFor(*column, keyOf(e))(ctx, e);
}

// Step 2: the plan's items take their numbers in the order step 5 queues
// them, the command's outcome last. A new incident's INCIDENT_START has
// its number already -- the incident's, taken first, when the cell decided.
void StateMachine::numberPlanItems(Plan& p) {
    for (uint8_t i = 0; i < p.messageCount; ++i)
    {
        if (p.messages[i].seq == 0)
        {
            p.messages[i].seq = services_.outbox.takeSeq();
        }
    }
    if (p.reply != Plan::Reply::None)
    {
        p.replyItem = services_.outbox.takeSeq();
    }
}

// Executes the plan in the order of spec 5.2, section 9.4.
void StateMachine::commit(Plan& p) {
    // 1. Exit actions: operations and timers.
    if (p.cancelAuth != 0) services_.auth.cancel(p.cancelAuth);
    if (p.abortUpdate) services_.ota.abortUpdate();
    if (p.cancelPositioning) services_.positioning.cancel();
    if (p.cancelAllTimers)
    {
        services_.timers.cancelAll();
    }
    else
    {
        for (size_t i = 0; i < kTimerTypeCount; ++i)
        {
            const auto t = static_cast<TimerType>(i);
            if ((p.cancelTimers & Plan::bit(t)) != 0)
            {
                services_.timers.cancel(t);
            }
        }
    }

    // 2. The decision in RAM was made by the cell; the plan's items take
    //    their numbers now, before the snapshot.
    numberPlanItems(p);

    // 3. Broken loops out of service before the snapshot: a reset in between
    //    is harmless (finding N4).
    if (p.retireLoops) services_.tamper.retireBrokenLoops();

    // 4. The snapshot, with lastCmdSeq, before anything goes to the radio.
    persistSnapshotIfChanged();
    //    The retained data: RTC memory, no wear, written on every change.
    const RetainedState ret = retained();
    if (!savedRetained_ || *savedRetained_ != ret) {
        services_.retained.save(ret);
        savedRetained_ = ret;
    }

    // 5. Messages and the command reply. The reply names the incident the
    // device is in after the step, whatever the cell did.
    for (uint8_t i = 0; i < p.messageCount; ++i) services_.outbox.enqueue(p.messages[i]);
    const IncidentId incident = pos_.state == State::Incident ? f_.incidentId : 0;
    switch (p.reply) {
        case Plan::Reply::None: break;
        case Plan::Reply::Ack:  services_.reply.ack(p.replySeq, p.replyItem, incident); break;
        case Plan::Reply::Nack: services_.reply.nack(p.replySeq, p.replyItem, p.refusal, incident); break;
    }

    // 6. Entry actions: sensor, timers, operations.
    const SensorSetting sensor = sensorFor(pos_.state, pos_.movement, pos_.powerMode);
    if (!sensorApplied_ || *sensorApplied_ != sensor) {
        services_.sensor.setMode(sensor.mode, sensor.profile);
        sensorApplied_ = sensor;
    }
    for (uint8_t i = 0; i < p.armCount; ++i)
    {
        services_.timers.arm(p.arms[i].type, p.arms[i].delayUs);
    }
    if (p.requestCheck != 0) services_.auth.requestCheck(p.requestCheck);
    if (p.captureParkingPoint) services_.positioning.captureParkingPoint();
    if (p.requestTrackPoint) services_.positioning.requestTrackPoint();
    if (p.startUpdate) services_.ota.startUpdate(p.startUpdateSeq);

    // 7. The session last.
    if (p.session) services_.outbox.requestSession();

    // 8.
    if (p.reboot) services_.ota.reboot();
}

void StateMachine::persistIfChanged() {
    persistSnapshotIfChanged();
}

// One rule for a transition (commit(), step 4) and for the insurance write
// before sleep: write if the snapshot differs from the last one written
// successfully. A failed write keeps persisted_ as it was, so the next call
// tries again.
void StateMachine::persistSnapshotIfChanged() {
    const MachineSnapshot snap = snapshot();
    if (persisted_ && *persisted_ == snap)
        return;
    if (services_.snapshots.persist(snap))
    {
        persisted_ = snap;
    }
    else
    {
        // Not a reason to stay silent on the radio; the insurance write
        // before sleep tries again.
        services_.diagnostics.increment(Counter::PersistFailed);
        services_.log.error(kTag, "snapshot write failed");
    }
}

MachineSnapshot StateMachine::snapshot() const {
    MachineSnapshot n;
    n.position = SnapshotPosition{pos_, f_.incidentId};
    n.movementConfirmed = f_.movementConfirmed;
    n.incidentTxStep = f_.incidentTxStep;
    n.depletedCause = f_.depletedCause;
    n.lastCmdSeq = f_.lastCmdSeq;
    return n;
}

RetainedState StateMachine::retained() const {
    RetainedState r;
    r.stateEnteredUs = f_.stateEnteredUs;
    r.lastKeyConfirmedUs = f_.lastKeyConfirmedUs;
    r.lastKeyConfirmedValid = f_.lastKeyConfirmedValid;
    return r;
}

} // namespace ubisum
