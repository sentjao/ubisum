#include "core/loop/SleepPolicy.h"
#include "core/loop/Unreachable.h"

namespace ubisum {

namespace {

bool allowedNormal(State s, Movement m, bool externalPower) {
    switch (s) {
        case State::Guard:
            return true;
        case State::Incident:
            // Only "stopped for a minute" sleeps; moving / just-stopped does not.
            return m == Movement::Stopped1Min;
        case State::Setup:
            // Never sleeps on external power: it advertises for the app (G5).
            return !externalPower;
        case State::Check:
        case State::Trip:
        case State::Service:
            return false;
    }
    unreachable();
}

} // namespace

bool deepSleepAllowed(State state, Movement movement, PowerMode power,
                      bool externalPower) {
    switch (power) {
        case PowerMode::Depleted:
            return true;  // Any state: wakes only on the PMU / recheck.
        case PowerMode::Normal:
            return allowedNormal(state, movement, externalPower);
    }
    unreachable();
}

} // namespace ubisum
