#pragma once
#include "core/Interface.h"
#include "core/Timers.h"
#include <cstdint>

namespace ubisum {

// The machine's timers (event loop spec 8; part II 17.2, decisions F3, G14,
// H2). No arming numbers: a fired timer is a bare notice Timer(type), and the
// machine calls consume(type) for EVERY delivered Timer before choosing a
// cell, in every position and power mode (H2). The timer table is the only
// source of truth about armed timers; the machine keeps no copy of it.
class IMachineTimers : Interface {
public:
    virtual ~IMachineTimers() = default;

    // deadline = now + delayUs; replaces the type's previous entry.
    virtual void arm(TimerType type, uint64_t delayUs) = 0;
    virtual void cancel(TimerType type) = 0;
    // The machine's entries only (entry into DISCHARGED).
    virtual void cancelAll() = 0;
    virtual bool isArmed(TimerType type) const = 0;
    // Expired -> free it and true; else false (the notice is stale -> ignore).
    virtual bool consume(TimerType type) = 0;
};

} // namespace ubisum
