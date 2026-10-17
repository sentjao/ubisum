#pragma once
#include "IStateHandler.h"

namespace ubisum::handlers {

// Any state in PowerMode::Depleted: a freeze (spec 5.2, section 7.0).
class DepletedHandler final : public IStateHandler {
public:
    constexpr DepletedHandler() = default;
    void handle(Ctx& c, const Event& e) const override;
};

} // namespace ubisum::handlers
