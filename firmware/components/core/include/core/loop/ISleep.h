#pragma once
#include "core/loop/SleepPlan.h"

namespace ubisum {

// Deep sleep, called only by app_main's loop (event loop spec 5.3):
//   for (;;) { plan = loop.runUntilSleep(); sleep.tryDeepSleep(plan); }
// The core makes no non-returning calls, so it stays testable.
class ISleep {
public:
    virtual ~ISleep() = default;

    ISleep(const ISleep&) = delete;
    ISleep& operator=(const ISleep&) = delete;

    // Sets the wake sources from the plan and sleeps deeply; on success it does
    // not return. For a Regular plan the board implementation runs
    // LastSleepCheck (gate, four conditions) and reads the levels of the wake
    // pins before sleeping (L4); it returns false when it cancelled. Forced and
    // SafeMode are never cancelled and do not close the gate (G1).
    virtual bool tryDeepSleep(const SleepPlan& plan) = 0;

protected:
    ISleep() = default;
};

} // namespace ubisum
