#pragma once
#include "core/Interface.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// The timer side seen by the planners and the last check before sleep (event
// loop spec 5.5, 8).
class ITimerSchedule : Interface {
public:
    virtual ~ITimerSchedule() = default;

    // The earliest deadline among ALL armed entries -- the machine's and the
    // services' (I4) -- INCLUDING expired ones, except machine entries already
    // in the timer port (a non-empty port holds them). A service entry counts
    // until consume(): a notified, untaken one keeps the deadline in the past
    // and blocks sleep (H3, I6). Empty when nothing is armed.
    virtual std::optional<uint64_t> nextDeadline() const = 0;
};

// The loop's line in every pass (spec 7, decision J2): lay out what expired by
// IClock, then check entries the owner was told about and, while free, did not
// take (J3, L1). The loop is the only one that lays out while awake: there is
// no separate alarm, the loop's own wait ends at the next lay-out deadline.
//
// layoutExpired() takes no moment: the timer service reads the clock itself,
// under its own mutex, as every other writer of its moments does. A moment read
// earlier by the loop could be older than one another task just stored (P1).
class ITimerLayout : Interface {
public:
    virtual ~ITimerLayout() = default;
    virtual void layoutExpired() = 0;

    // The earliest stored deadline among armed entries that still have to be
    // laid out, INCLUDING ones already in the past: an entry that ripened
    // after this pass's lay-out must still end the wait, or nothing would
    // wake the loop for it. A past moment makes the wait one tick; the next
    // pass lays the entry out, and from then on it no longer counts here.
    // Entries already laid out (in the port, or the owner told) do not count:
    // a busy owner's untaken job must not make the loop wake every tick.
    // Empty when nothing waits for a lay-out. Reads no clock.
    virtual std::optional<uint64_t> nextLayoutDeadline() const = 0;
};

} // namespace ubisum
