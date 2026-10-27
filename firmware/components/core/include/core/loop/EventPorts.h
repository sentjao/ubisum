#pragma once
#include "core/Event.h"
#include "core/loop/IPorts.h"
#include "core/loop/TypeSetPort.h"
#include <etl/vector.h>
#include <cstddef>
#include <cstdint>

namespace ubisum {

// The timer port as an IEventPort: a taken type becomes a bare "look at the
// table" notice (decision G14).
class TimerEventPort : public IEventPort {
public:
    explicit TimerEventPort(TypeSetPort& port) : port_(port) {}

    std::optional<Event> take() override {
        if (const auto t = port_.take())
            return Event::createTimer(*t);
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
