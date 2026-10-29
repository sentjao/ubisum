#pragma once
#include "core/Interface.h"
#include "core/Event.h"
#include "core/Types.h"
#include "core/loop/FaultKind.h"
#include <cstdint>

namespace ubisum {

// What the core does, told outward. The core only tells; it never asks the
// trace anything back, and nothing the trace does changes the core's course.
// On the board the trace writes debug lines for the bench; the release log
// level strips them. On the host the test rig counts and hooks with it.
class ICoreTrace : Interface {
public:
    virtual ~ICoreTrace() = default;

    // A fault recorded by the core itself (the loop, the registry, the timer
    // service, the ports), after the fault record has taken it.
    virtual void faultRecorded(FaultKind kind, uint16_t detail) = 0;

    // The loop is about to hand an event to the machine; the breadcrumb is
    // already written.
    virtual void handling(EventType eventType, State state, Movement movement, PowerMode power) = 0;
};

} // namespace ubisum
