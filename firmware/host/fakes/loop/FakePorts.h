#pragma once
#include "core/Event.h"
#include "core/loop/IPorts.h"
#include "loop/Log.h"

#include <deque>
#include <optional>
#include <vector>

namespace ubisum::fakes {

// The loop's view of the ports, scripted: events to hand out, a forced
// "non-empty" answer, and the receipts.
class FakePorts : public IPorts {
public:
    explicit FakePorts(Log* log = nullptr) : log_(log) {}
    std::deque<Event> items;
    bool forceNonEmpty = false;
    std::vector<EventType> deliveredEvents;
    int takeCount = 0;

    void preload(const Event& e) { items.push_back(e); }

    std::optional<Event> takeNext() override {
        ++takeCount;
        if (items.empty()) return std::nullopt;
        Event e = items.front();
        items.pop_front();
        if (log_) log_->push_back("take");
        return e;
    }
    bool anyNonEmpty() const override { return forceNonEmpty || !items.empty(); }
    void delivered(const Event& e) override {
        deliveredEvents.push_back(e.type());
        if (log_) log_->push_back("delivered");
    }
private:
    Log* log_;
};

} // namespace ubisum::fakes
