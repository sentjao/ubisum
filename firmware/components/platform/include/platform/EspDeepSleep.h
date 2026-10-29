#pragma once
#include "core/IClock.h"
#include "core/ILog.h"
#include "core/loop/ISleep.h"
#include "core/loop/LastSleepCheck.h"

namespace ubisum {

// Deep sleep by the loop's plan. A regular plan passes the sleep gate and the
// last check first, and may be cancelled; a forced or safe-mode plan is never
// cancelled and does not touch the gate.
//
// Only the RTC timer wakes the chip for now: the motion sensor, the tamper
// loops and the PMU have no drivers yet, so their pins are not set up. Before
// every sleep a line in the log says what was asked and what was set up; a
// sleep with no wake source at all is a warning.
class EspDeepSleep : public ISleep {
public:
    EspDeepSleep(LastSleepCheck& check, const IClock& clock, ILog& log)
        : check_(check), clock_(clock), log_(log) {}

    bool tryDeepSleep(const SleepPlan& plan) override;

    // A deadline already past still sleeps this long: the timer needs a moment
    // in the future.
    static constexpr uint64_t kShortestSleepUs = 1'000;

private:
    LastSleepCheck& check_;
    const IClock&   clock_;
    ILog&           log_;
};

} // namespace ubisum
