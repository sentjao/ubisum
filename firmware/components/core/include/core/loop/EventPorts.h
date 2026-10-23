#pragma once
#include "core/Event.h"
#include "core/loop/IPorts.h"
#include "core/loop/CircularPortBuffer.h"
#include "core/loop/TypeSetPort.h"
#include <etl/vector.h>
#include <cstddef>
#include <cstdint>
#include <initializer_list>

namespace ubisum {

// A port of one source: a CircularPortBuffer of Events seen as one IEventPort.
// Owns a fixed set of event types (one port per source, spec 9.1). The
// SourceLimit detail is the event type.
template <size_t N, PortKind Kind>
class CircularEventPort : public IEventPort {
public:
    CircularEventPort(IPortLock& lock, IWakeSignal& wake, IFaultSink& faults,
                  std::initializer_list<EventType> owned)
        : buffer_(lock, wake, faults) {
        for (EventType t : owned) owned_ |= bit(t);
    }

    // The source's narrow interface calls this (one method per EventType).
    void post(const Event& e) { buffer_.post(e, static_cast<uint16_t>(e.type())); }

    std::optional<Event> take() override { return buffer_.take(); }
    bool nonEmpty() const override { return buffer_.nonEmpty(); }
    bool owns(EventType t) const override { return (owned_ & bit(t)) != 0; }

private:
    static_assert(kEventTypeCount <= 32, "the owned mask is 32 bits");
    static uint32_t bit(EventType t) { return 1u << static_cast<size_t>(t); }

    CircularPortBuffer<Event, N, Kind> buffer_;
    uint32_t owned_ = 0;
};

// The timer port as an IEventPort: a taken type becomes a bare "look at the
// table" notice (decision G14). Until part II drops TimerId from Event, the
// notice carries kNoTimer.
class TimerEventPort : public IEventPort {
public:
    explicit TimerEventPort(TypeSetPort& port) : port_(port) {}

    std::optional<Event> take() override {
        if (const auto t = port_.take()) return Event::timer(*t, kNoTimer);
        return std::nullopt;
    }
    bool nonEmpty() const override { return port_.nonEmpty(); }
    bool owns(EventType t) const override { return t == EventType::Timer; }
    // delivered(): a no-op -- the in-port bit is cleared at take (G14).

private:
    TypeSetPort& port_;
};

// All ports and the round-robin walk (event loop spec 9.1, decision I1). The
// walk order is the order of add(); each takeNext() starts after the port that
// gave the last event, so every event waits at most one round.
class PortSet : public IPorts {
public:
    static constexpr size_t kMaxPorts = 16;

    // app_main only, before the loop. More than kMaxPorts asserts (ETL check).
    void add(IEventPort& p) { ports_.push_back(&p); }

    std::optional<Event> takeNext() override {
        const size_t n = ports_.size();
        for (size_t i = 0; i < n; ++i) {
            const size_t k = (cursor_ + i) % n;
            if (auto e = ports_[k]->take()) {
                cursor_ = (k + 1) % n;
                return e;
            }
        }
        return std::nullopt;
    }

    bool anyNonEmpty() const override {
        for (const IEventPort* p : ports_) {
            if (p->nonEmpty()) return true;
        }
        return false;
    }

    void delivered(const Event& e) override {
        for (IEventPort* p : ports_) {
            if (p->owns(e.type())) { p->delivered(e); return; }
        }
    }

private:
    etl::vector<IEventPort*, kMaxPorts> ports_;  // Fixed capacity, no heap.
    size_t cursor_ = 0;
};

} // namespace ubisum
