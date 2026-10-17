#pragma once
#include "IStateHandler.h"

namespace ubisum::handlers {

// Trip: everything common to Moving and Stopped; the movement events and the two movement timers differ.
class TripHandlerBase : public IStateHandler {
public:
    void handle(Ctx& c, const Event& e) const final;

protected:
    constexpr TripHandlerBase() = default;
    ~TripHandlerBase() = default;

    virtual void onMotionStarted(Ctx& c) const = 0;
    virtual void onMotionStopped(Ctx& c) const = 0;
    virtual void onTripRecheck(Ctx& c) const = 0;
    virtual void onAutosleep(Ctx& c) const = 0;
};

} // namespace ubisum::handlers
