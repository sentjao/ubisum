#pragma once
#include "core/Types.h"

namespace ubisum {

// The machine's position: the three axes and the reasons. Cells read it but
// cannot change it directly: a transition goes through Ctx::go() and friends,
// which also record the exit and entry actions.
struct Position {
    State        state         = State::Setup;
    Movement     movement      = Movement::Stopped;
    PowerMode    powerMode     = PowerMode::Normal;
    StateReasons reasons       = StateReasons::of(StateReason::Unbound);
    StateReason  primaryReason = StateReason::Unbound;

    friend bool operator==(const Position&, const Position&) = default;
};

} // namespace ubisum
