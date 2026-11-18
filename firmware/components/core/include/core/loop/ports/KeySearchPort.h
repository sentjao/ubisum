#pragma once
#include "core/Event.h"
#include "core/Types.h"
#include "core/loop/CircularPortBuffer.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IPortLock.h"
#include "core/loop/IPorts.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/ports/IKeySearchEvents.h"
#include "core/loop/ports/PortBuffers.h"
#include <optional>

namespace ubisum {

class KeySearchPort : public IKeySearchEvents, public IEventPort {
public:
    KeySearchPort(IPortLock& lock, IWakeSignal& wake, IFaultSink& faults) : buffer_(lock, wake, faults) {}

    void movementAllowed(AuthOp op, KeyKind kind, KeyId keyId) override
    {
        detail::put(buffer_, Event::createMovementAllowed(op, kind, keyId));
    }
    void movementUnverifiable(AuthOp op) override { detail::put(buffer_, Event::createMovementUnverifiable(op)); }

    std::optional<Event> take() override { return buffer_.take(); }
    bool nonEmpty() const override { return buffer_.nonEmpty(); }
    bool owns(EventType t) const override
    {
        return t == EventType::MovementAllowed || t == EventType::MovementUnverifiable;
    }

private:
    detail::EventBuffer<1, PortKind::Message> buffer_;
};

} // namespace ubisum
