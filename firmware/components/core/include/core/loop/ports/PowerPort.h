#pragma once
#include "core/Event.h"
#include "core/Types.h"
#include "core/loop/CircularPortBuffer.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IPortLock.h"
#include "core/loop/IPorts.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/ports/IPowerEvents.h"
#include "core/loop/ports/PortBuffers.h"
#include <optional>

namespace ubisum {

// Two states, a buffer each: the charge (reserve, recovered) and
// external power. Within a buffer the latest replaces the earlier one.
class PowerPort : public IPowerEvents, public IEventPort {
public:
    PowerPort(IPortLock& chargeLock, IPortLock& externalLock, IWakeSignal& wake, IFaultSink& faults)
        : charge_(chargeLock, wake, faults), external_(externalLock, wake, faults)
    {
    }

    void batteryReserve() override { detail::put(charge_, Event::createBatteryReserve()); }
    void batteryRecovered() override { detail::put(charge_, Event::createBatteryRecovered()); }
    void externalPowerConnected() override { detail::put(external_, Event::createExternalPowerConnected()); }
    void externalPowerDisconnected() override { detail::put(external_, Event::createExternalPowerDisconnected()); }

    std::optional<Event> take() override { return detail::takeInTurn(charge_, external_, externalFirst_); }
    bool nonEmpty() const override { return charge_.nonEmpty() || external_.nonEmpty(); }
    bool owns(EventType t) const override
    {
        return t == EventType::BatteryReserve || t == EventType::BatteryRecovered ||
               t == EventType::ExternalPowerConnected || t == EventType::ExternalPowerDisconnected;
    }

private:
    detail::EventBuffer<1, PortKind::State> charge_;
    detail::EventBuffer<1, PortKind::State> external_;
    bool externalFirst_ = false;   // Loop task only.
};

} // namespace ubisum
