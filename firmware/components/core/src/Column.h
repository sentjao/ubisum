#pragma once
#include "core/StateMachine.h"
#include <cstddef>
#include <cstdint>
#include <optional>

namespace ubisum {

// The column of the cell table (table document, draft 3, section 3): the ten
// allowed (State, Movement) pairs of spec 5.2, section 4.1, and Depleted as one
// column for every state (a freeze).
enum class Column : uint8_t {
    Setup,
    Guard,
    CheckMoving,
    CheckStopped,
    TripMoving,
    TripStopped,
    IncidentMoving,
    IncidentStopped,
    IncidentStopped1Min,
    Service,
    Depleted,
    Count,  // The number of columns; never a real column.
};

inline constexpr std::size_t kColumnCount = static_cast<std::size_t>(Column::Count);

// Depleted wins over the pair. An invalid pair has no column: a bug, handled
// by StateMachine::handle() as a program error.
std::optional<Column> columnOf(const Position& p);

} // namespace ubisum
