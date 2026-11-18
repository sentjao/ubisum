#pragma once
#include "core/Event.h"
#include "core/Types.h"
#include "core/loop/CircularPortBuffer.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IPortLock.h"
#include "core/loop/IPorts.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/ports/IOtaEvents.h"
#include "core/loop/ports/PortBuffers.h"
#include <optional>

namespace ubisum {

class OtaPort : public IOtaEvents, public IEventPort {
public:
    OtaPort(IPortLock& lock, IWakeSignal& wake, IFaultSink& faults) : buffer_(lock, wake, faults) {}

    void otaFinished(OtaOutcome outcome) override { detail::put(buffer_, Event::createOtaFinished(outcome)); }

    std::optional<Event> take() override { return buffer_.take(); }
    bool nonEmpty() const override { return buffer_.nonEmpty(); }
    bool owns(EventType t) const override { return t == EventType::OtaFinished; }

private:
    detail::EventBuffer<1, PortKind::Message> buffer_;
};

} // namespace ubisum
