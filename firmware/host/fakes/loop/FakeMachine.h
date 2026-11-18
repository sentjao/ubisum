#pragma once
#include "core/Event.h"
#include "core/Types.h"
#include "core/loop/IMachine.h"
#include "loop/Log.h"

#include <functional>
#include <vector>

namespace ubisum::fakes {

class FakeMachine : public IMachine {
public:
    explicit FakeMachine(Log* log = nullptr) : log_(log) {}
    State     st = State::Guard;
    Movement  mv = Movement::Stopped;
    PowerMode pw = PowerMode::Normal;
    std::vector<EventType> handled;
    std::function<void(const Event&)> onHandle;
    int persistCount = 0;

    void handle(const Event& e) override {
        handled.push_back(e.type());
        if (log_) log_->push_back("handle");
        if (onHandle) onHandle(e);
    }
    State     state() const override { return st; }
    Movement  movement() const override { return mv; }
    PowerMode powerMode() const override { return pw; }
    void persistIfChanged() override { ++persistCount; if (log_) log_->push_back("persist"); }
private:
    Log* log_;
};

} // namespace ubisum::fakes
