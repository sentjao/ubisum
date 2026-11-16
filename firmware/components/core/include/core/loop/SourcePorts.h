#pragma once
#include "core/Event.h"
#include "core/loop/CircularPortBuffer.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IPorts.h"
#include "core/loop/IPortLock.h"
#include "core/loop/ISourcePorts.h"
#include "core/loop/IWakeSignal.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace ubisum {

// The ports behind the narrow interfaces of ISourcePorts.h. Each port is two
// things: its source's interface, which builds the event and puts it into the
// port's buffer, and an IEventPort, through which the loop takes it. How many
// buffers a port has is its own business: the loop sees one port.
//
// The buffers keep the port contract (CircularPortBuffer): put under the
// port's lock, release it, record a replaced message, ring.

namespace detail {

template <size_t N, PortKind Kind>
using EventBuffer = CircularPortBuffer<Event, N, Kind>;

// A replaced message is recorded with the event type as its detail.
template <size_t N, PortKind Kind>
void put(EventBuffer<N, Kind>& buffer, const Event& e)
{
    buffer.post(e, static_cast<uint16_t>(e.type()));
}

// Two buffers of one port, taken in turn: after one gives an event, the other
// is asked first next time. Called by the loop task only.
template <class A, class B>
std::optional<Event> takeInTurn(A& a, B& b, bool& bFirst)
{
    std::optional<Event> e;
    if (bFirst)
    {
        e = b.take();
    }
    else
    {
        e = a.take();
    }
    if (e)
    {
        bFirst = !bFirst;
        return e;
    }
    if (bFirst)
        return a.take();
    return b.take();
}

} // namespace detail

class BindingPort : public IBindingEvents, public IEventPort {
public:
    BindingPort(IPortLock& lock, IWakeSignal& wake, IFaultSink& faults) : buffer_(lock, wake, faults) {}

    void bindingComplete() override { detail::put(buffer_, Event::createBindingComplete()); }

    std::optional<Event> take() override { return buffer_.take(); }
    bool nonEmpty() const override { return buffer_.nonEmpty(); }
    bool owns(EventType t) const override { return t == EventType::BindingComplete; }

private:
    detail::EventBuffer<1, PortKind::Message> buffer_;
};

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

// The command in work, and its receipt. The port numbers every command it is
// given; the receipt names the number the loop has handled, so a late
// receipt of an earlier command never answers for a later one. The loop calls
// delivered() after handle().
class CommandPort : public ICommandEvents, public IEventPort {
public:
    CommandPort(IPortLock& lock, IWakeSignal& wake, IFaultSink& faults) : buffer_(lock, wake, faults), faults_(faults)
    {
    }

    void cmdStolen(CmdSeq seq) override { putCommand(Event::createCommand(EventType::CmdStolen, seq)); }
    void cmdCloseIncident(CmdSeq seq, IncidentId incident) override
    {
        putCommand(Event::createCloseIncident(seq, incident));
    }
    void cmdSetConfig(CmdSeq seq) override { putCommand(Event::createCommand(EventType::CmdSetConfig, seq)); }
    void cmdOta(CmdSeq seq) override { putCommand(Event::createCommand(EventType::CmdOta, seq)); }
    void cmdCloseStolen(CmdSeq seq, IncidentId incident) override
    {
        putCommand(Event::createCloseStolen(seq, incident));
    }
    void cmdRefused(CmdSeq seq, const CommandRefusal& refusal) override
    {
        putCommand(Event::createRefused(seq, refusal));
    }
    bool lastCommandHandled() const override
    {
        return handledNumber_.load(std::memory_order_acquire) == putNumber_.load(std::memory_order_acquire);
    }

    std::optional<Event> take() override
    {
        const std::optional<Numbered> n = buffer_.take();
        if (!n)
            return std::nullopt;
        takenNumber_ = n->number;
        return n->event;
    }
    bool nonEmpty() const override { return buffer_.nonEmpty(); }
    bool owns(EventType t) const override
    {
        return t == EventType::CmdStolen || t == EventType::CmdCloseIncident || t == EventType::CmdSetConfig ||
               t == EventType::CmdOta || t == EventType::CmdCloseStolen || t == EventType::CmdRefused;
    }
    void delivered(const Event& e) override
    {
        if (e.isCommand())
        {
            handledNumber_.store(takenNumber_, std::memory_order_release);
        }
    }

private:
    struct Numbered {
        Event    event;
        uint32_t number;
    };

    // The number is published before the command is put: the processor never
    // sees "handled" for a command still in the port. A command put before
    // the last one was handled breaks the processor's rule; it is recorded
    // even when the buffer had room and nothing was replaced.
    void putCommand(const Event& command)
    {
        const uint32_t last = putNumber_.load(std::memory_order_relaxed);   // Processor task only.
        const bool lastHandled = handledNumber_.load(std::memory_order_acquire) == last;
        putNumber_.store(last + 1, std::memory_order_release);
        const auto type = static_cast<uint16_t>(command.type());
        buffer_.post(Numbered{command, last + 1}, type);
        if (!lastHandled)
        {
            faults_.record(FaultKind::SourceLimit, type);
        }
    }

    CircularPortBuffer<Numbered, 1, PortKind::Message> buffer_;
    IFaultSink&           faults_;
    std::atomic<uint32_t> putNumber_{0};
    std::atomic<uint32_t> handledNumber_{0};
    uint32_t              takenNumber_ = 0;   // Loop task only.
};

// The fault port: a flag, set by the fault record after its critical section,
// taken by the loop. A plain atomic, so the record's section never touches a
// port lock.
class FaultEventPort : public IFaultEvents, public IEventPort {
public:
    explicit FaultEventPort(IWakeSignal& wake) : wake_(wake) {}

    void faultRecorded() override
    {
        pending_.store(true, std::memory_order_release);
        wake_.ring();
    }

    std::optional<Event> take() override
    {
        if (!pending_.exchange(false, std::memory_order_acq_rel))
            return std::nullopt;
        return Event::createFaultRecorded();
    }
    bool nonEmpty() const override { return pending_.load(std::memory_order_acquire); }
    bool owns(EventType t) const override { return t == EventType::FaultRecorded; }

    // Takes the flag off without an event: for the start that restores the
    // machine, which takes the whole record into account anyway.
    void clear() { pending_.store(false, std::memory_order_release); }

private:
    IWakeSignal&      wake_;
    std::atomic<bool> pending_{false};
};

} // namespace ubisum
