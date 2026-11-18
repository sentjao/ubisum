#pragma once
#include "core/Event.h"
#include "core/Types.h"
#include "core/loop/CircularPortBuffer.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IPortLock.h"
#include "core/loop/IPorts.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/ports/IMotionEvents.h"
#include "core/loop/ports/PortBuffers.h"
#include <optional>

namespace ubisum {

// Two events, oldest pushed out: a start and a stop that both came before the
// loop took them arrive both, in order.
class MotionPort : public IMotionEvents, public IEventPort {
public:
    MotionPort(IPortLock& lock, IWakeSignal& wake, IFaultSink& faults) : buffer_(lock, wake, faults) {}

    void motionStarted() override { detail::put(buffer_, Event::createMotionStarted()); }
    void motionStopped() override { detail::put(buffer_, Event::createMotionStopped()); }

    std::optional<Event> take() override { return buffer_.take(); }
    bool nonEmpty() const override { return buffer_.nonEmpty(); }
    bool owns(EventType t) const override
    {
        return t == EventType::MotionStarted || t == EventType::MotionStopped;
    }

private:
    detail::EventBuffer<2, PortKind::State> buffer_;
};

} // namespace ubisum
