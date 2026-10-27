#pragma once
#include "core/Config.h"
#include "core/Types.h"
#include "core/loop/ActivityRegistry.h"
#include "core/loop/ForcedSleepState.h"
#include "core/loop/GuardLimits.h"
#include "core/loop/IMachine.h"
#include "core/loop/IExternalPower.h"
#include "core/loop/ISleepPlanner.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// Layer 3 (awake limits) and the reading side of layer 2 (a stuck operation):
// the emergency exit (decision F1, F4, F6, F15, G13). Decides only -- the fault
// record for an awake limit is written in prepareSleep, and the operation
// timeout was already recorded by registry.checkGuards (event loop spec
// section 12.2, 12.3).
//
// The awake-time counts live in RAM here, not in flash, and all of them start
// at the entry into the current position in this wake-up (decision F1; A5b
// finding N1). Deep sleep is forbidden in any position that has
// maxStateDurationUs, so that count never needs to survive a sleep; the other
// two limits are set only where the device sleeps and bound one wake-up there. nextCheckTimeout() reports when a limit (or the
// 5 s grace after an operation timeout) will next be reached, so a quiet loop
// still reaches the forced sleep (decision F15).
class ForcedSleepPlanner : public ISleepPlanner {
public:
    ForcedSleepPlanner(IMachine& machine, IExternalPower& power,
                       ActivityRegistry& registry, ForcedSleepState& forced)
        : machine_(machine), power_(power), registry_(registry),
          forced_(forced) {}

    std::optional<SleepPlan> plan(uint64_t nowUs) override;
    std::optional<uint64_t>  nextCheckTimeout(uint64_t nowUs) override;

private:
    GuardLimits limitsNow() const;
    // Starts the counts over on the first call, on a position change and on a
    // change of the limits that apply; keeps them otherwise. Call once at the
    // top of plan(). The limits it reads are the ones the whole pass uses
    // (lastLimits_): external power is set by another task and may change
    // between two reads.
    void track(uint64_t nowUs);
    SleepPlan forcedPlan(uint64_t nowUs, ForcedCause cause) const;

    IMachine&            machine_;
    IExternalPower&        power_;
    ActivityRegistry&    registry_;
    ForcedSleepState&    forced_;

    bool      started_   = false;
    State     lastState_    = State::Setup;
    Movement  lastMovement_ = Movement::Stopped;
    PowerMode lastPower_    = PowerMode::Normal;
    GuardLimits lastLimits_;               // The limits the counts run against.
    uint64_t  stateStartUs_ = 0;   // Current position entered, in this wake-up.
    std::optional<uint64_t> idleSinceUs_;  // Free in this position since; empty while busy.
};

} // namespace ubisum
