#pragma once
#include "core/Types.h"
#include "core/loop/SleepPlan.h"
#include <cassert>
#include <cstdint>

namespace ubisum {

// The AwakeLimit detail: a mixed-radix index of the limit's cause and the
// position (event loop spec 12.6, decision I8) -- like flattening a
// multi-dimensional array in C#: row * width + col.
//
//     cause + 3 * (state + 6 * (movement + 3 * power)),  0 ... 107
//
// cause: 0 idle, 1 ceiling in the position, 2 state duration. OperationStuck is not an
// AwakeLimit (J11). The backend decodes with % and /. A change of this layout is
// a format change of FaultRecordData: change its magic.
inline constexpr uint16_t kAwakeCauses    = 3;
inline constexpr uint16_t kStates         = 6;
inline constexpr uint16_t kMovements      = 3;
inline constexpr uint16_t kPowerModes     = 2;
inline constexpr uint32_t kAwakeLimitDetails = kAwakeCauses * kStates * kMovements * kPowerModes;
static_assert(kAwakeLimitDetails == 108 && kAwakeLimitDetails <= 0xFFFF, "AwakeLimit detail layout");
static_assert(static_cast<uint16_t>(State::Service) + 1 == kStates, "State count changed: new layout + magic");
static_assert(static_cast<uint16_t>(Movement::Stopped1Min) + 1 == kMovements, "Movement count changed");
static_assert(static_cast<uint16_t>(PowerMode::Depleted) + 1 == kPowerModes, "PowerMode count changed");

constexpr uint16_t awakeCauseIndex(ForcedCause c) {
    switch (c) {
        case ForcedCause::IdleLimit:          return 0;
        case ForcedCause::AwakeInPositionLimit:  return 1;
        case ForcedCause::StateDurationLimit: return 2;
        case ForcedCause::None:
        case ForcedCause::OperationStuck:
            break;
    }
    return 0xFFFF;  // Not an AwakeLimit cause.
}

inline uint16_t awakeLimitDetail(ForcedCause cause, State s, Movement m, PowerMode p) {
    const uint16_t c = awakeCauseIndex(cause);
    assert(c < kAwakeCauses && "not an awake-limit cause");
    return static_cast<uint16_t>(
        c + kAwakeCauses * (static_cast<uint16_t>(s) +
                            kStates * (static_cast<uint16_t>(m) + kMovements * static_cast<uint16_t>(p))));
}

struct AwakeLimitDecoded {
    uint16_t cause;
    State     state;
    Movement  movement;
    PowerMode power;
};

// The backend's side, here for the round-trip test.
inline AwakeLimitDecoded decodeAwakeLimitDetail(uint16_t detail) {
    uint32_t d = detail;
    AwakeLimitDecoded r{};
    r.cause    = static_cast<uint16_t>(d % kAwakeCauses);   d /= kAwakeCauses;
    r.state    = static_cast<State>(d % kStates);           d /= kStates;
    r.movement = static_cast<Movement>(d % kMovements);     d /= kMovements;
    r.power    = static_cast<PowerMode>(d);
    return r;
}

} // namespace ubisum
