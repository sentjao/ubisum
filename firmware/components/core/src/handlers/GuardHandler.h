#pragma once
#include "IStateHandler.h"

namespace ubisum::handlers {

// Guard / Stopped: parked, deep sleep.
class GuardHandler final : public IStateHandler {
public:
    constexpr GuardHandler() = default;
    void handle(Ctx& c, const Event& e) const override;
};

} // namespace ubisum::handlers
