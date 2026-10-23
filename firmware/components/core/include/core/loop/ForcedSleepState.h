#pragma once
#include "core/loop/LoopConfig.h"
#include <cstdint>

namespace ubisum {

// The forced/safe-mode sleep mark and backoff step, in RTC memory that is lost
// on a reset (decision F4, G1). Held by reference so the owner decides where
// the bytes live.
struct ForcedSleepData {
    bool    mark       = false;  // Set before a forced / safe-mode sleep.
    uint8_t backoffStep = 0;     // Index into the pause ladder.
};

class ForcedSleepState {
public:
    explicit ForcedSleepState(ForcedSleepData& data) : d_(data) {}

    // Set the mark and climb one ladder step. Written last in prepareSleep, so
    // a watchdog reset during the radio ladder is seen as a real Watchdog, not
    // masked as ForcedSleep (decision G1).
    void markAndStepUp() {
        d_.mark = true;
        if (d_.backoffStep + 1 < kForcedBackoffCount) ++d_.backoffStep;
        else d_.backoffStep = kForcedBackoffCount - 1;
    }

    // Reset at start after an ordinary deep-sleep wake: the last cycle reached
    // a regular sleep, so it was normal (decision G1).
    void reset() {
        d_.mark = false;
        d_.backoffStep = 0;
    }

    void clearMark() { d_.mark = false; }
    bool mark() const { return d_.mark; }
    uint8_t backoffStep() const { return d_.backoffStep; }
    uint64_t pauseUs() const { return forcedBackoffUs(d_.backoffStep); }

private:
    ForcedSleepData& d_;
};

} // namespace ubisum
