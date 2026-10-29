#pragma once
#include "core/ILog.h"
#include "core/loop/IWatchdog.h"

namespace ubisum {

// The task watchdog, for the calling task. A failure of ESP-IDF here is
// logged, never fatal: the loop goes on, unwatched for a while, rather than
// stopping the device.
class EspWatchdog : public IWatchdog {
public:
    explicit EspWatchdog(ILog& log) : log_(log) {}

    void subscribe() override;
    void unsubscribe() override;
    // Fed only from the loop and from the radio ladder. A task not subscribed
    // -- the main task on the safe-mode path -- is not an error.
    void feed() override;

private:
    ILog& log_;
};

} // namespace ubisum
