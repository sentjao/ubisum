#include "core/loop/ForcedSleepPlanner.h"
#include "core/loop/GuardLimits.h"
#include <cassert>

namespace ubisum
{

    GuardLimits ForcedSleepPlanner::limitsNow() const
    {
        return guardLimitsFor(machine_.state(), machine_.movement(), machine_.powerMode(),
                              power_.externalPower());
    }

    void ForcedSleepPlanner::track(uint64_t nowUs)
    {
        const State s = machine_.state();
        const Movement m = machine_.movement();
        const PowerMode p = machine_.powerMode();
        const GuardLimits limits = limitsNow();

        // A new position -- the first look in this wake-up, or a change of any
        // axis: every count starts over (decision F1; A5b finding N1). Nothing
        // measured in the previous position carries into this one: a trip with
        // no operation running is not "idle" in the Guard that follows it.
        // The same when the limits that apply change within the position:
        // Setup on external power has none, off it the sleeping ones -- time
        // spent on the charger is not idle under limits that did not apply
        // then (A2b review, R5-1). In Guard the charger changes no limit, so
        // it starts nothing over.
        const bool positionChanged = s != lastState_ || m != lastMovement_ || p != lastPower_;
        if (!started_ || positionChanged || limits != lastLimits_)
        {
            started_ = true;
            stateStartUs_ = nowUs;
            idleSinceUs_.reset();
        }
        lastState_ = s;
        lastMovement_ = m;
        lastPower_ = p;
        lastLimits_ = limits;

        // Idle = awake in this position with nothing busy. The mark resets the
        // moment anything is busy, so maxIdleUs measures only an uninterrupted
        // idle stretch (F6).
        if (registry_.anyBusy())
        {
            idleSinceUs_.reset();
        }
        else if (!idleSinceUs_)
        {
            idleSinceUs_ = nowUs;
        }
    }

    SleepPlan ForcedSleepPlanner::forcedPlan(uint64_t nowUs, ForcedCause cause) const
    {
        // The pause uses the current backoff step; prepareSleep steps it up after
        // (decision G1). The factory enforces motion/tamper off, pmu on (decision F5).
        return SleepPlan::forced(cause, nowUs + forced_.pauseUs());
    }

    std::optional<SleepPlan> ForcedSleepPlanner::plan(uint64_t nowUs)
    {
        track(nowUs);

        // Layer 2 (read side): an operation that was timed out and is still busy
        // past the grace period (decision F15). checkGuards already recorded the
        // OperationTimeout fault; this only turns it into a forced sleep.
        if (registry_.stuckOperation(nowUs))
        {
            return forcedPlan(nowUs, ForcedCause::OperationStuck);
        }

        // Layer 3: the awake limits of the current position -- the ones
        // track() read and started the counts against. Reading them again here
        // could see external power changed by its task in between: limits
        // that never applied would meet counts that were not restarted for
        // them. A later change wakes the loop, and the next track() starts
        // the counts over first.
        const GuardLimits& lim = lastLimits_;
        if (lim.maxAwakeInPositionUs && nowUs - stateStartUs_ >= *lim.maxAwakeInPositionUs)
        {
            return forcedPlan(nowUs, ForcedCause::AwakeInPositionLimit);
        }
        if (lim.maxStateDurationUs && nowUs - stateStartUs_ >= *lim.maxStateDurationUs)
        {
            return forcedPlan(nowUs, ForcedCause::StateDurationLimit);
        }
        if (lim.maxIdleUs && idleSinceUs_ && nowUs - *idleSinceUs_ >= *lim.maxIdleUs)
        {
            return forcedPlan(nowUs, ForcedCause::IdleLimit);
        }
        return std::nullopt;
    }

    std::optional<uint64_t> ForcedSleepPlanner::nextCheckTimeout(uint64_t /*nowUs*/)
    {
        // Must be called after plan() in the same pass: the RAM marks read below
        // (stateStartUs_/idleSinceUs_) are only valid once plan()'s
        // track() has run (decision A4).
        assert(started_);
        std::optional<uint64_t> earliest;
        const auto consider = [&](uint64_t t)
        {
            if (!earliest || t < *earliest)
            {
                earliest = t;
            }
        };

        // The next moment to look at a busy operation: its guard deadline (where
        // checkGuards starts recovery), or -- once warned -- the grace point after
        // it (where a still-stuck operation forces the sleep). nextGuardCheck keeps
        // a warned, now-past deadline out, so the loop does not spin at tick rate
        // through the 5 s window (decision F15; review-2 K10).
        if (const auto g = registry_.nextGuardCheck())
        {
            consider(*g);
        }

        // The limits of this pass, as in plan(): no event was handled since,
        // so only external power could differ, and its change wakes the loop.
        const GuardLimits& lim = lastLimits_;
        if (lim.maxAwakeInPositionUs)
        {
            consider(stateStartUs_ + *lim.maxAwakeInPositionUs);
        }
        if (lim.maxStateDurationUs)
        {
            consider(stateStartUs_ + *lim.maxStateDurationUs);
        }
        if (lim.maxIdleUs && idleSinceUs_)
        {
            consider(*idleSinceUs_ + *lim.maxIdleUs);
        }

        return earliest;
    }

} // namespace ubisum
