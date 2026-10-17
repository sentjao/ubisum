#pragma once
#include "TripHandlerBase.h"

namespace ubisum::handlers {

// Trip / Moving.
class TripMovingHandler final : public TripHandlerBase {
public:
    constexpr TripMovingHandler() = default;

protected:
    void onMotionStarted(Ctx& c) const override;
    void onMotionStopped(Ctx& c) const override;
    void onTripRecheck(Ctx& c) const override;
    void onAutosleep(Ctx& c) const override;
};

} // namespace ubisum::handlers
