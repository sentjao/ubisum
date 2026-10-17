#pragma once
#include "CheckHandlerBase.h"

namespace ubisum::handlers {

// Check / Moving.
class CheckMovingHandler final : public CheckHandlerBase {
public:
    constexpr CheckMovingHandler() = default;

protected:
    void onMotionStarted(Ctx& c) const override;
    void onMotionStopped(Ctx& c) const override;
};

} // namespace ubisum::handlers
