#pragma once
#include "core/State.h"
#include "core/Event.h"
#include "core/IClock.h"
#include "core/ILog.h"
#include <cstdint>

namespace ubisum {

// Автомат состояний трекера (HLD §5).
// Зависит ТОЛЬКО от интерфейсов (IClock, ILog) — ни одного заголовка ESP-IDF.
// Поэтому компилируется и под ESP32, и нативно на ПК для тестов.
class StateMachine {
public:
    StateMachine(IClock& clock, ILog& log);

    // Обработать одно событие. Возвращает состояние после обработки.
    // Run-to-completion: один вызов полностью доводит переход до конца.
    State handle(const Event& e);

    State state() const { return state_; }

private:
    void transitionTo(State next, const Event& cause);

    IClock&  clock_;
    ILog&    log_;
    State    state_;
    uint64_t stateEnteredUs_;
};

} // namespace ubisum
