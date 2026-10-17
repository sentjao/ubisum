#pragma once
#include "core/Interface.h"
#include "core/Timers.h"
#include <cstdint>

namespace ubisum {

// The scheduler's timer table in RTC memory (spec 5.2, section 6). Survives
// deep sleep; lost on a reset. A fired timer arrives as Event::timer(type, id).
class ITimers : Interface {
public:
    virtual ~ITimers() = default;

    // Arms after a delay. Cancels the previous arming of the same type.
    // Returns the new number, never kNoTimer.
    virtual TimerId arm(TimerType type, uint64_t delayUs) = 0;

    // A fired event already in the queue is then dropped by its stale number.
    virtual void cancel(TimerType type) = 0;

    // All types, including Heartbeat (entry into Depleted).
    virtual void cancelAll() = 0;

    // Current armings; read by StateMachine::start() after deep sleep.
    virtual TimerIds currentIds() const = 0;
};

} // namespace ubisum
