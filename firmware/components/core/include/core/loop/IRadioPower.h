#pragma once
#include "core/Interface.h"

namespace ubisum {

// Turning the radio off before a forced / safe-mode sleep (decision F4, G6,
// H8). The modem is a separate chip on the PMU rail: deep sleep stops only the
// ESP32, so the loop must bring the modem rail down itself through the ladder
// (event loop spec section 12.4). The board implementation holds IWatchdog and
// feeds it between ladder steps itself -- the one feed point outside deliver()
// (decision H7). forceOff() returns when the modem rail is down; it is
// time-boxed and never waits on another task.
class IRadioPower : Interface {
public:
    virtual ~IRadioPower() = default;
    virtual void forceOff() = 0;
};

} // namespace ubisum
