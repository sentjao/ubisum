#pragma once
#include "core/State.h"
#include "core/Event.h"
#include "core/IClock.h"
#include "core/ILog.h"
#include <cstdint>

namespace ubisum {

// Tracker state machine (HLD section 5).
// Depends only on interfaces (IClock, ILog) and includes no ESP-IDF headers,
// so it builds both for the ESP32 and natively on a PC for tests.
class StateMachine {
public:
    StateMachine(IClock& clock, ILog& log);

    // Handles one event and returns the state after handling it.
    // Run-to-completion: one call fully finishes the transition.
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
