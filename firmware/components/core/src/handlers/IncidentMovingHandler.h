#pragma once
#include "IncidentHandlerBase.h"

namespace ubisum::handlers {

// Incident / Moving.
class IncidentMovingHandler final : public IncidentHandlerBase {
public:
    constexpr IncidentMovingHandler() = default;

protected:
    void onMotionStarted(Ctx& c) const override;
    void onMotionStopped(Ctx& c) const override;
    void onStill(Ctx& c) const override;
    void onMovementConfirm(Ctx& c) const override;
};

} // namespace ubisum::handlers
