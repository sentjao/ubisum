#include "core/loop/GuardLimits.h"
#include "core/loop/LoopConfig.h"
#include "core/loop/Unreachable.h"

namespace ubisum {

namespace {

// The limits of a "sleeping" position: idle and a ceiling per stay, no state
// duration (deep sleep is allowed, so a duration count would reset every wake).
GuardLimits sleeping() {
    return {kMaxIdleUs, kMaxAwakeInPositionUs, std::nullopt};
}

// Incident limits depend on movement: only "stopped for a minute" sleeps.
GuardLimits incidentLimits(Movement m) {
    switch (m) {
        case Movement::Moving:      return {};          // Rides for hours; layer 3 off.
        case Movement::Stopped:     return {};          // Stopped < 1 min: still busy.
        case Movement::Stopped1Min: return sleeping();  // Parked at the thief's.
    }
    unreachable();
}

GuardLimits normalLimits(State s, Movement m, bool externalPower, uint64_t maxAwakeServiceUs) {
    switch (s) {
        case State::Setup:
            // On external power SETUP stays awake on purpose (G5); off power it
            // sleeps at once, so the ceiling guards an error that holds it busy.
            return externalPower ? GuardLimits{} : sleeping();
        case State::Guard:
            return sleeping();
        case State::Check:
            return {std::nullopt, std::nullopt, kCheckStateDurationUs};
        case State::Trip:
            return {};  // Rides for hours; only the machine's own timers.
        case State::Incident:
            return incidentLimits(m);
        case State::Service:
            return {std::nullopt, std::nullopt, maxAwakeServiceUs};
    }
    unreachable();
}

} // namespace

GuardLimits guardLimitsFor(State state, Movement movement, PowerMode power,
                           bool externalPower, uint64_t maxAwakeServiceUs) {
    switch (power) {
        case PowerMode::Depleted:
            // The power mode has priority over the state (HLD section 5.1).
            return sleeping();
        case PowerMode::Normal:
            return normalLimits(state, movement, externalPower, maxAwakeServiceUs);
    }
    unreachable();
}

} // namespace ubisum
