#pragma once
#include "core/Interface.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// The loop's doorbell (event loop spec 5.1, decision I1, I5, J4). There is no
// shared queue: every port has its own buffer, and this one signal says
// "something appeared in some port, some operation ended, or a timer was armed
// from another task".
//
// Three ordering rules prove there is no lost wake-up (spec 5.1):
//   1. A source puts the event, releases the port lock, THEN rings.
//   2. The loop waits and takes the ring in ONE call (never "clear, then wait").
//   3. The loop takes an event under the port lock and handles it after.
//
// The ring is a latch, not an edge: a ring before the wait makes the wait
// return at once. Repeated rings before a wait merge into one.
//
// On the board: a task notification of the loop task. On the host: a flag and
// a condition variable checked under its mutex.
class IWakeSignal : Interface {
public:
    virtual ~IWakeSignal() = default;

    // Any task; does not wait.
    virtual void ring() = 0;

    // The loop task only. Waits until rung or until the absolute IClock moment
    // wakeByUs; the ring is taken by this same call. Empty = no deadline. The
    // platform converts to ticks at the last moment, at least one tick (a past
    // moment never spins the loop, H3) and below "forever" (decision I5).
    virtual void waitUntil(std::optional<uint64_t> wakeByUs) = 0;
};

} // namespace ubisum
