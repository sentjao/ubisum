#pragma once
#include "IStateHandler.h"

namespace ubisum::handlers {

// Check: everything common to Moving and Stopped; the movement events differ.
class CheckHandlerBase : public IStateHandler {
public:
    void handle(Ctx& c, const Event& e) const final;

protected:
    constexpr CheckHandlerBase() = default;
    ~CheckHandlerBase() = default;

    virtual void onMotionStarted(Ctx& c) const = 0;
    virtual void onMotionStopped(Ctx& c) const = 0;
};

} // namespace ubisum::handlers
