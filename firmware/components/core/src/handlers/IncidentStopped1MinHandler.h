#pragma once
#include "IncidentHandlerBase.h"

namespace ubisum::handlers {

// Incident / Stopped1Min: stopped for a minute or more.
class IncidentStopped1MinHandler final : public IncidentHandlerBase {
public:
    constexpr IncidentStopped1MinHandler() = default;

protected:
    void onMotionStarted(Ctx& c) const override;
    void onMotionStopped(Ctx& c) const override;
    void onStill(Ctx& c) const override;
    void onMovementConfirm(Ctx& c) const override;
};

} // namespace ubisum::handlers
