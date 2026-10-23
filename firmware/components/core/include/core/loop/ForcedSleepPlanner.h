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
// The awake-time counts live in RAM here, not in flash: deep sleep is forbidden
// in any position that has maxStateDurationUs, so a count never needs to
// survive a sleep (decision F1). nextCheckTimeout() reports when a limit (or the
// 5 s grace after an operation timeout) will next be reached, so a quiet loop
// still reaches the forced sleep (decision F15).
class ForcedSleepPlanner : public ISleepPlanner {
public:
    ForcedSleepPlanner(IMachine& machine, IExternalPower& power,
                       ActivityRegistry& registry, ForcedSleepState& forced,
                       const MachineConfig& config)
        : machine_(machine), power_(power), registry_(registry),
          forced_(forced), config_(config) {}

    std::optional<SleepPlan> plan(uint64_t nowUs) override;
    std::optional<uint64_t>  nextCheckTimeout(uint64_t nowUs) override;

private:
    GuardLimits limitsNow() const;
    // Resets the per-wake / per-state / idle marks on the first call and on a
    // position change; keeps them otherwise. Call once at the top of plan().
    void track(uint64_t nowUs);
    SleepPlan forcedPlan(uint64_t nowUs, ForcedCause cause) const;

    IMachine&            machine_;
    IExternalPower&        power_;
    ActivityRegistry&    registry_;
    ForcedSleepState&    forced_;
    const MachineConfig& config_;

    bool      started_   = false;
    State     lastState_    = State::Setup;
    Movement  lastMovement_ = Movement::Stopped;
    PowerMode lastPower_    = PowerMode::Normal;
    uint64_t  wakeStartUs_  = 0;   // This wake-up began.
    uint64_t  stateStartUs_ = 0;   // Current position entered.
    std::optional<uint64_t> idleSinceUs_;  // Free (nothing busy) since; empty while busy.
};

} // namespace ubisum
