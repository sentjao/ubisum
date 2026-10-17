#pragma once
#include "CheckHandlerBase.h"

namespace ubisum::handlers {

// Check / Stopped.
class CheckStoppedHandler final : public CheckHandlerBase {
public:
    constexpr CheckStoppedHandler() = default;

protected:
    void onMotionStarted(Ctx& c) const override;
    void onMotionStopped(Ctx& c) const override;
};

} // namespace ubisum::handlers
