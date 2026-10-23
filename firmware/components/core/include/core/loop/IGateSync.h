#pragma once
#include "core/Interface.h"
#include <cstdint>

namespace ubisum {

// The platform half of the sleep gate (event loop spec 5.3, decision J1, L7).
//
//   lock() / unlock()   -- the gate's mutex (board: FreeRTOS mutex).
//   waitOpenSignal(t)   -- called WITHOUT the lock: wait until signalOpen() or
//                          the timeout. Spurious returns are fine: the gate
//                          re-checks its flag under the lock and waits again.
//   signalOpen()        -- wakes every waiter (board: set the "open" bit of an
//                          event group).
//   clearOpenSignal()   -- the gate closed (board: clear that bit).
//
// The waiters use an event group, not the task notification: a service task's
// notification already carries its order mask (decision L7).
class IGateSync : Interface {
public:
    virtual ~IGateSync() = default;
    virtual void lock() = 0;
    virtual void unlock() = 0;
    virtual void waitOpenSignal(uint64_t timeoutUs) = 0;
    virtual void signalOpen() = 0;
    virtual void clearOpenSignal() = 0;
};

} // namespace ubisum
