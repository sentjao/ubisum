#pragma once
#include "core/loop/ActivityRegistry.h"
#include "core/loop/IExternalPower.h"
#include "core/loop/IMachine.h"
#include "core/loop/IPorts.h"
#include "core/loop/ISleepPlanner.h"
#include "core/loop/ITimerSchedule.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// The ordinary deep sleep (event loop spec 11.3). Decides only.
//
// A plan only on FOUR conditions (F4, G2, I1):
//   (1) every port is empty;
//   (2) nothing is busy -- read BEFORE the deadline (I6): a source arms while
//       busy, so once "not busy" is seen the arm already happened;
//   (3) the position allows deep sleep;
//   (4) the wake deadline (one table: machine and services, I4) is absent or
//       not too soon.
//
// nextCheckTimeout() gives a moment ONLY when the deadline's closeness is the
// one thing that blocks sleep (J14). If ports, busy sources or the policy block
// it, there is no moment: a port rings, an operation's end rings (J4), the
// policy changes only by an event. Otherwise a past deadline of a notified
// entry whose owner is busy would make the loop spin at tick rate.
class RegularSleepPlanner : public ISleepPlanner {
public:
    RegularSleepPlanner(IPorts& ports, ActivityRegistry& registry,
                        IMachine& machine, IExternalPower& power,
                        ITimerSchedule& timers)
        : ports_(ports), registry_(registry), machine_(machine),
          power_(power), timers_(timers) {}

    std::optional<SleepPlan> plan(uint64_t nowUs) override;
    std::optional<uint64_t>  nextCheckTimeout(uint64_t nowUs) override;

private:
    bool sleepAllowedHere() const;

    IPorts&           ports_;
    ActivityRegistry& registry_;
    IMachine&         machine_;
    IExternalPower&   power_;
    ITimerSchedule&   timers_;
};

} // namespace ubisum
