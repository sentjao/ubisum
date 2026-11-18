#pragma once
#include "core/Event.h"
#include "core/Types.h"
#include "core/loop/IBreadcrumb.h"
#include "loop/Log.h"

#include <cstdint>
#include <functional>

namespace ubisum::fakes {

class FakeBreadcrumb : public IBreadcrumb {
public:
    explicit FakeBreadcrumb(Log* log = nullptr) : log_(log) {}
    int beginCount = 0, endCount = 0;
    uint16_t lastEventType = 0;
    uint8_t  lastState = 0, lastMovement = 0, lastPower = 0;
    // Optional: runs first, before the machine handles the event. A test may
    // throw from it to cut the power at exactly this moment (assembly tests).
    std::function<void(EventType, State, Movement, PowerMode)> onBegin;
    void beginHandling(EventType eventType, State state, Movement movement, PowerMode power) override {
        if (onBegin)
        {
            onBegin(eventType, state, movement, power);
        }
        ++beginCount;
        lastEventType = static_cast<uint16_t>(eventType);
        lastState = static_cast<uint8_t>(state);
        lastMovement = static_cast<uint8_t>(movement);
        lastPower = static_cast<uint8_t>(power);
        if (log_) log_->push_back("begin");
    }
    void endHandling() override { ++endCount; if (log_) log_->push_back("end"); }
private:
    Log* log_;
};

} // namespace ubisum::fakes
