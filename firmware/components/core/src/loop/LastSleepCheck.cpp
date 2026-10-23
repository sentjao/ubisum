#include "core/loop/LastSleepCheck.h"
#include <cassert>

namespace ubisum {

bool LastSleepCheck::closeAndCheck(const SleepPlan& plan) {
    assert(plan.reason() == SleepReason::Regular && "only a regular sleep is ever cancelled (G1)");
    gate_.close();  // From here on no operation can start (J1).

    bool cancel = registry_.anyBusy()            // (1) busy first
               || ports_.anyNonEmpty();          // (2)
    if (!cancel) {
        const std::optional<uint64_t> now = timers_.nextDeadline();
        const std::optional<uint64_t> planned = plan.wakeAtUs();
        const bool changed = now && (!planned || *now < *planned);  // (3), J13
        const bool tooSoon = now && tooSoonForDeepSleep(*now, clock_.nowMonotonicUs());  // (4)
        cancel = changed || tooSoon;
    }
    if (cancel) gate_.open();  // Waiters at the gate proceed as usual.
    return !cancel;
}

} // namespace ubisum
