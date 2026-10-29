#pragma once
#include "core/loop/ForcedSleepState.h"
#include "core/loop/IChipStartReasons.h"
#include "core/loop/StartFacts.h"

namespace ubisum {

// Turns the chip's account and the forced-sleep mark into the facts of this
// start:
//   - the forced-sleep mark counts only on a wake from deep sleep; after a
//     reset (a panic, a watchdog) the start goes by that reset;
//   - a software reset into an image that waits to be confirmed is the reboot
//     after an OTA update (the reason HELLO and the report give; it does not
//     reset the crash counter);
//   - a wake from deep sleep with the mark is the recovery path, its reason
//     ForcedSleep; without the mark it is the ordinary wake;
//   - any other reason is the recovery path with that reason.
class StartFactsReader {
public:
    StartFactsReader(const IChipStartReasons& chip, const ForcedSleepData& forcedSleep)
        : chip_(chip), forcedSleep_(forcedSleep)
    {
    }

    StartFacts read() const;

private:
    const IChipStartReasons& chip_;
    const ForcedSleepData&   forcedSleep_;
};

} // namespace ubisum
