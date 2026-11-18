#pragma once
#include "core/Event.h"
#include "core/loop/IPorts.h"

#include <deque>
#include <optional>

namespace ubisum::fakes {

// A scripted single port for the PortSet tests.
class FakeEventPort : public IEventPort {
public:
    explicit FakeEventPort(EventType owned) : owned_(owned) {}
    std::deque<Event> items;
    int deliveredCount = 0;
    std::optional<Event> take() override {
        if (items.empty()) return std::nullopt;
        Event e = items.front();
        items.pop_front();
        return e;
    }
    bool nonEmpty() const override { return !items.empty(); }
    bool owns(EventType t) const override { return t == owned_; }
    void delivered(const Event&) override { ++deliveredCount; }
private:
    EventType owned_;
};

} // namespace ubisum::fakes
