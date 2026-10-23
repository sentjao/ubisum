#pragma once
#include "core/Timers.h"
#include "core/loop/IPortLock.h"
#include <etl/circular_buffer.h>
#include <cstdint>
#include <optional>

namespace ubisum {

// The timer port (event loop spec 4, 8, 9.1; decisions G14, J8, L7): a ring of
// TimerType with capacity kTimerTypeCount plus an "in the port" mask. A type
// already in the port is not put again, so the ring never fills up -- unlike a
// CircularPortBuffer, nothing is ever pushed out.
//
// The mask is a field of this port and is read and written only under its lock
// (L7): the timer service reads it while laying out (TimerService mutex ->
// port lock), the loop clears it when it takes the type (port lock).
//
// The ring is rung by the timer service after its own mutex is released, not
// here.
class TypeSetPort {
public:
    explicit TypeSetPort(IPortLock& lock) : lock_(lock) {}

    TypeSetPort(const TypeSetPort&) = delete;
    TypeSetPort& operator=(const TypeSetPort&) = delete;

    // Puts the type unless it is already in the port. Returns true if put.
    bool put(TimerType t) {
        PortGuard g(lock_);
        const uint32_t bit = 1u << timerIndex(t);
        if (inPort_ & bit) return false;
        inPort_ |= bit;
        types_.push(t);  // Never full: at most one of each type (the mask).
        return true;
    }

    // Takes the oldest type and clears its bit at the take, not at delivered():
    // a handler that re-arms the same type with delay 0 gets it laid out again
    // at once (G14).
    std::optional<TimerType> take() {
        PortGuard g(lock_);
        if (types_.empty()) return std::nullopt;
        const TimerType t = types_.front();
        types_.pop();
        inPort_ &= ~(1u << timerIndex(t));
        return t;
    }

    bool contains(TimerType t) const {
        PortGuard g(lock_);
        return (inPort_ & (1u << timerIndex(t))) != 0;
    }

    bool nonEmpty() const {
        PortGuard g(lock_);
        return !types_.empty();
    }

private:
    static_assert(kTimerTypeCount <= 32, "the in-port mask is 32 bits");

    IPortLock& lock_;
    etl::circular_buffer<TimerType, kTimerTypeCount> types_;  // Under lock_.
    uint32_t inPort_ = 0;                                     // Under lock_.
};

} // namespace ubisum
