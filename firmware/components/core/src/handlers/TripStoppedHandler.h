#pragma once
#include "TripHandlerBase.h"

namespace ubisum::handlers {

// Trip / Stopped.
class TripStoppedHandler final : public TripHandlerBase {
public:
    constexpr TripStoppedHandler() = default;

protected:
    void onMotionStarted(Ctx& c) const override;
    void onMotionStopped(Ctx& c) const override;
    void onTripRecheck(Ctx& c) const override;
    void onAutosleep(Ctx& c) const override;
};

} // namespace ubisum::handlers
