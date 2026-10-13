#include "core/StateMachine.h"

namespace ubisum {

namespace {

// Transition table: (from state, on event [, which timer]) -> to state.
// One row per cell of the "state x event" matrix (HLD section 5.3).
//
// A cell that is not listed means "ignore". This is a known weakness: an
// ignored cell and a forgotten cell look the same. The state machine spec
// replaces it with explicit Ignore rows plus a completeness test.
struct Rule {
    State     from;
    EventType on;
    TimerId   timer;  // Used only when on == EventType::Timer.
    State     to;

    bool matches(State s, const Event& e) const {
        if (from != s || on != e.type()) return false;
        if (on == EventType::Timer && timer != e.timer()) return false;
        return true;
    }
};

const Rule kRules[] = {
    { State::Setup, EventType::BindingComplete,      TimerId::None,      State::Guard    },

    { State::Guard, EventType::MotionStarted,        TimerId::None,      State::Check    },

    { State::Check, EventType::MovementAllowed,      TimerId::None,      State::Trip     },
    { State::Check, EventType::MovementDenied,       TimerId::None,      State::Incident },
    { State::Check, EventType::MovementUnverifiable, TimerId::None,      State::Incident },
    // Second filtering level (HLD 9.1): real but short movement that stopped
    // before the authorization decision. A late answer to the abandoned
    // request finds no Check cell and is ignored.
    { State::Check, EventType::MotionStopped,        TimerId::None,      State::Guard    },

    { State::Trip,  EventType::Timer,                TimerId::Autosleep, State::Guard    },
    // Token lost during a trip: re-run the authorization chain (HLD section 5).
    // TODO(spec): only while moving; when parked, autosleep closes the trip.
    // Needs the motion phase sub-state.
    { State::Trip,  EventType::PresenceLost,         TimerId::None,      State::Check    },
};

} // namespace

StateMachine::StateMachine(IClock& clock, ILog& log)
    : clock_(clock), log_(log), state_(State::Setup),
      stateEnteredUs_(clock.nowMonotonicUs()) {
    log_.info("init -> SETUP");
}

State StateMachine::handle(const Event& e) {
    // Rules that apply "from any state" (HLD section 5).
    // TODO(spec): expand into explicit table rows.

    // Battery below reserve: from any state into BatteryDepleted.
    if (e.type() == EventType::BatteryReserve && state_ != State::BatteryDepleted) {
        transitionTo(State::BatteryDepleted, e);
        return state_;
    }

    // Tamper is unconditional, highest priority. Not in Setup (loops are being
    // installed) and not in BatteryDepleted (nothing happens there).
    // TODO(spec): Tamper during Trip is still open in the HLD (A-11).
    if (e.isTamper() && state_ != State::Setup && state_ != State::BatteryDepleted) {
        transitionTo(State::Incident, e);
        return state_;
    }

    for (const Rule& r : kRules) {
        if (r.matches(state_, e)) {
            transitionTo(r.to, e);
            return state_;
        }
    }

    // No cell for this event in this state: ignore it.
    log_.info("ignored event");
    return state_;
}

void StateMachine::transitionTo(State next, const Event& cause) {
    // TODO(spec): cause goes into the incident causes list.
    (void)cause;
    // TODO(spec): feeds the time-in-state counter (HLD 18.1).
    stateEnteredUs_ = clock_.nowMonotonicUs();
    state_ = next;
    log_.info(stateName(next));
}

} // namespace ubisum
