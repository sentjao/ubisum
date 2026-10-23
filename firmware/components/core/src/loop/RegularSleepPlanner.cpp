#include "core/loop/RegularSleepPlanner.h"
#include "core/loop/SleepPolicy.h"

namespace ubisum {

namespace {

// Whether this position should wake on the motion sensor (HLD section 6.3).
// In Depleted the sensor is off. [ПРОВЕРИТЬ against HLD 6.3 wake table.]
bool motionWake(State state, Movement movement, PowerMode power) {
    if (power == PowerMode::Depleted) return false;
    switch (state) {
        case State::Guard:    return true;   // A trip may begin.
        case State::Incident: return movement == Movement::Stopped1Min;  // Parked: may resume.
        case State::Setup:
        case State::Check:
        case State::Trip:
        case State::Service:
            return false;  // These positions do not deep-sleep anyway.
    }
    return false;
}

} // namespace

bool RegularSleepPlanner::sleepAllowedHere() const {
    return deepSleepAllowed(machine_.state(), machine_.movement(), machine_.powerMode(),
                            power_.externalPower());
}

std::optional<SleepPlan> RegularSleepPlanner::plan(uint64_t nowUs) {
    if (ports_.anyNonEmpty())  return std::nullopt;   // (1)
    if (registry_.anyBusy())   return std::nullopt;   // (2) busy before the deadline (I6)
    if (!sleepAllowedHere())   return std::nullopt;   // (3)

    // (4) Empty: only the PMU wakes us (decision H9).
    const std::optional<uint64_t> wakeAt = timers_.nextDeadline();
    if (wakeAt && tooSoonForDeepSleep(*wakeAt, nowUs)) return std::nullopt;  // The loop waits instead.

    // tamperMask: supplied by the tamper service when it is wired in part II.
    return SleepPlan::regular(wakeAt, motionWake(machine_.state(), machine_.movement(),
                                                 machine_.powerMode()),
                              /*tamperMask*/ 0);
}

std::optional<uint64_t> RegularSleepPlanner::nextCheckTimeout(uint64_t nowUs) {
    // Their end rings the loop: a port (5.1), an operation's end (J4).
    if (ports_.anyNonEmpty() || registry_.anyBusy() || !sleepAllowedHere()) return std::nullopt;
    const std::optional<uint64_t> wakeAt = timers_.nextDeadline();
    // A past moment: the platform waits one tick (5.1); the loop lays it out (J2).
    if (wakeAt && tooSoonForDeepSleep(*wakeAt, nowUs)) return wakeAt;
    return std::nullopt;
}

} // namespace ubisum
