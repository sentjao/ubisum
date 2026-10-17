#pragma once
#include "../Ctx.h"
#include "core/Event.h"
#include "core/Types.h"

// State handlers (state machine spec, part II, 18.5; spec 5.2, section 11).
//
// One handler per allowed (State, Movement) pair of PowerMode::Normal, one for
// Depleted, one for invalid pairs. Handlers have no fields; there is one static
// instance of each (constinit: ready at build time, no heap). A state with
// several movements has a base class with ONE switch over every event type
// (template method); the derived classes give only what differs. The switch
// has no default: with -Wswitch-enum (MSVC C4061) as an error, a forgotten
// event does not compile. A case is a cell of the matrix of spec 5.2,
// section 7; "note n" refers to section 7.4.

namespace ubisum::handlers {

class IStateHandler {
public:
    virtual void handle(Ctx& c, const Event& e) const = 0;

protected:
    constexpr IStateHandler() = default;
    ~IStateHandler() = default;
};

// Chooses the handler by the three axes, anew for every event.
const IStateHandler& select(State s, Movement m, PowerMode p);

} // namespace ubisum::handlers
