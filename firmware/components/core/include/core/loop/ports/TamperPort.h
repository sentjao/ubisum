#pragma once
#include "core/Event.h"
#include "core/Types.h"
#include "core/loop/CircularPortBuffer.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IPortLock.h"
#include "core/loop/IPorts.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/ports/ITamperEvents.h"
#include "core/loop/ports/PortBuffers.h"
#include <optional>

namespace ubisum {

// A buffer per loop: a break of one loop never replaces the other's.
class TamperPort : public ITamperEvents, public IEventPort {
public:
    TamperPort(IPortLock& lockA, IPortLock& lockB, IWakeSignal& wake, IFaultSink& faults)
        : a_(lockA, wake, faults), b_(lockB, wake, faults)
    {
    }

    void tamperA() override { detail::put(a_, Event::createTamperA()); }
    void tamperB() override { detail::put(b_, Event::createTamperB()); }

    std::optional<Event> take() override { return detail::takeInTurn(a_, b_, bFirst_); }
    bool nonEmpty() const override { return a_.nonEmpty() || b_.nonEmpty(); }
    bool owns(EventType t) const override { return t == EventType::TamperA || t == EventType::TamperB; }

private:
    detail::EventBuffer<1, PortKind::State> a_;
    detail::EventBuffer<1, PortKind::State> b_;
    bool bFirst_ = false;   // Loop task only.
};

} // namespace ubisum
