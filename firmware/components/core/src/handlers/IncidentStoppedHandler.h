#pragma once
#include "IncidentHandlerBase.h"

namespace ubisum::handlers {

// Incident / Stopped: stopped for less than a minute.
class IncidentStoppedHandler final : public IncidentHandlerBase {
public:
    constexpr IncidentStoppedHandler() = default;

protected:
    void onMotionStarted(Ctx& c) const override;
    void onMotionStopped(Ctx& c) const override;
    void onStill(Ctx& c) const override;
    void onMovementConfirm(Ctx& c) const override;
};

} // namespace ubisum::handlers
