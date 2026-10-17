#pragma once
#include "IStateHandler.h"

namespace ubisum::handlers {

// Setup / Stopped: not bound yet.
class SetupHandler final : public IStateHandler {
public:
    constexpr SetupHandler() = default;
    void handle(Ctx& c, const Event& e) const override;
};

} // namespace ubisum::handlers
