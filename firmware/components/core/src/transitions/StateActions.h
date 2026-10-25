#pragma once
#include "../Ctx.h"
#include "core/Types.h"
#include <cstddef>
#include <cstdint>

// Exit and entry actions of the states (spec 5.2, section 9.3; table document,
// draft 3, section 7): what a change of state does, apart from the event that
// caused it. Two tables by State, checked at build time like the cell table.
// Ctx::go() and Ctx::restoreInto() run them; cells never call them directly.

namespace ubisum::transitions {

using ExitAction  = void (*)(Ctx&);
using EntryAction = void (*)(Ctx&, State from, Entry entry, bool confirmedIfStopped);

// The one column of the state tables.
enum class Action : uint8_t {
    Run,
    Count,
};

inline constexpr std::size_t kStateCount = static_cast<std::size_t>(State::Service) + 1;

ExitAction  exitActionFor(State s);
EntryAction entryActionFor(State s);

} // namespace ubisum::transitions
