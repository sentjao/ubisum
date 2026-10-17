#pragma once
#include "IStateHandler.h"

namespace ubisum::handlers {

// Incident: everything common to Moving, Stopped and Stopped1Min; the movement events and the two movement timers differ.
class IncidentHandlerBase : public IStateHandler {
public:
    void handle(Ctx& c, const Event& e) const final;

protected:
    constexpr IncidentHandlerBase() = default;
    ~IncidentHandlerBase() = default;

    virtual void onMotionStarted(Ctx& c) const = 0;
    virtual void onMotionStopped(Ctx& c) const = 0;
    virtual void onStill(Ctx& c) const = 0;
    virtual void onMovementConfirm(Ctx& c) const = 0;
};

} // namespace ubisum::handlers
