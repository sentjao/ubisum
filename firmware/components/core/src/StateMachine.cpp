#include "core/StateMachine.h"

namespace ubisum {

namespace {

// Таблица переходов: (из состояния, по событию [, по таймеру]) -> в состояние.
// Это и есть «матрица состояние × событие» из HLD §5.3, по одной клетке на строку.
// Клетки, которых здесь нет, означают «игнорировать» (HLD, правило 1:
// «не важно» — это тоже решение).
struct Rule {
    State     from;
    EventType on;
    TimerId   timer;  // значимо только если on == Timer
    State     to;
};

const Rule kRules[] = {
    { State::Setup, EventType::BindingComplete,  TimerId::None,      State::Guard    },

    { State::Guard, EventType::MotionStarted,    TimerId::None,      State::Check    },

    { State::Check, EventType::MovementAllowed,      TimerId::None,      State::Trip     },
    { State::Check, EventType::MovementDenied,       TimerId::None,      State::Incident },
    { State::Check, EventType::MovementUnverifiable, TimerId::None,      State::Incident },

    { State::Trip,  EventType::Timer,            TimerId::Autosleep, State::Guard    },
    { State::Trip,  EventType::PresenceLost,     TimerId::None,      State::Incident },
};

bool matches(const Rule& r, State s, const Event& e) {
    if (r.from != s || r.on != e.type) return false;
    if (e.type == EventType::Timer && r.timer != e.timer) return false;
    return true;
}

} // namespace

StateMachine::StateMachine(IClock& clock, ILog& log)
    : clock_(clock), log_(log), state_(State::Setup),
      stateEnteredUs_(clock.nowMonotonicUs()) {
    log_.info("init -> SETUP");
}

State StateMachine::handle(const Event& e) {
    // Глобальное правило (HLD §5.3): TAMPER из ЛЮБОГО состояния, кроме НАСТРОЙКИ,
    // — безусловный переход в ИНЦИДЕНТ, высший приоритет.
    if ((e.type == EventType::TamperA || e.type == EventType::TamperB)
        && state_ != State::Setup) {
        transitionTo(State::Incident, e);
        return state_;
    }

    for (const Rule& r : kRules) {
        if (matches(r, state_, e)) {
            transitionTo(r.to, e);
            return state_;
        }
    }

    // Нет клетки — игнорируем событие в этом состоянии.
    log_.info("ignored event");
    return state_;
}

void StateMachine::transitionTo(State next, const Event& cause) {
    (void)cause;
    stateEnteredUs_ = clock_.nowMonotonicUs();
    state_ = next;
    log_.info(stateName(next));
}

} // namespace ubisum
