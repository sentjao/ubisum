#pragma once
#include "core/Event.h"
#include "core/Interface.h"
#include <optional>

namespace ubisum {

// The loop's view of all event ports (event loop spec 5.1, decision I1). There
// is no shared queue: each port keeps its own buffer.
class IPorts : Interface {
public:
    virtual ~IPorts() = default;

    // Walk the ports round-robin from where the last call stopped; TAKE the
    // first event found (under its port's lock) and return it. Empty if every
    // port is empty. One event per pass: a chatty port cannot starve the rest.
    virtual std::optional<Event> takeNext() = 0;

    // Anything in any port: the regular planner and the last check before
    // sleep must not sleep then.
    virtual bool anyNonEmpty() const = 0;

    // handle() finished: the step is over. Only the command processor needs
    // it -- it moves on to its next command. A no-op for the other ports.
    virtual void delivered(const Event& e) = 0;
};

// One port as the round-robin walk sees it.
class IEventPort : Interface {
public:
    virtual ~IEventPort() = default;
    virtual std::optional<Event> take() = 0;
    virtual bool nonEmpty() const = 0;
    // Each EventType belongs to exactly one port: delivered() finds its port by type.
    virtual bool owns(EventType t) const = 0;
    virtual void delivered(const Event& /*e*/) {}
};

} // namespace ubisum
