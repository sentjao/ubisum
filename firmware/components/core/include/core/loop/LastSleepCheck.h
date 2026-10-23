#pragma once
#include "core/IClock.h"
#include "core/loop/ActivityRegistry.h"
#include "core/loop/IPorts.h"
#include "core/loop/ITimerSchedule.h"
#include "core/loop/SleepGate.h"
#include "core/loop/SleepPlan.h"

namespace ubisum {

// The core half of the last check before a REGULAR deep sleep (event loop spec
// 5.3; decisions G1, I6, J1, J6, J13, L3, L4, L8). The platform's
// ISleep::tryDeepSleep calls it; it lives in the core so it runs on the host.
//
//     // ISleep::tryDeepSleep, Regular only (loop task):
//     if (!check.closeAndCheck(plan)) return false;   // cancelled; gate reopened
//     configureWakeSources(plan);                     // ESP32 means only (L3)
//     if (anyLevelWakePinActive(plan)) {              // L4
//         check.reopen();
//         return false;
//     }
//     esp_deep_sleep_start();                         // never returns
//
// closeAndCheck() closes the gate first -- from then on no operation starts --
// then cancels the sleep if, in this order:
//   (1) some source is busy (read first: what it did before its end is visible);
//   (2) some port is non-empty;
//   (3) the earliest deadline, read again, is earlier than the plan's, or
//       appeared while the plan had none (J13);
//   (4) that deadline is too close (the same tooSoonForDeepSleep, G4).
// Forced and SafeMode never come here: they are never cancelled (G1).
//
// After closeAndCheck() returns true, the loop task must not enter an operation
// or touch a chip over a bus (L3): the gate asserts it.
class LastSleepCheck {
public:
    LastSleepCheck(SleepGate& gate, ActivityRegistry& registry, IPorts& ports,
                   ITimerSchedule& timers, const IClock& clock)
        : gate_(gate), registry_(registry), ports_(ports), timers_(timers), clock_(clock) {}

    // true: sleep now, the gate stays closed (the reset reopens it).
    // false: cancelled, the gate is open again.
    bool closeAndCheck(const SleepPlan& plan);

    // A wake pin is already active after closeAndCheck() returned true (L4).
    void reopen() { gate_.open(); }

private:
    SleepGate&        gate_;
    ActivityRegistry& registry_;
    IPorts&           ports_;
    ITimerSchedule&   timers_;
    const IClock&     clock_;
};

} // namespace ubisum
