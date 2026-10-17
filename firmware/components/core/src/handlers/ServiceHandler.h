#pragma once
#include "IStateHandler.h"

namespace ubisum::handlers {

// Service / Stopped: a firmware update.
class ServiceHandler final : public IStateHandler {
public:
    constexpr ServiceHandler() = default;
    void handle(Ctx& c, const Event& e) const override;
};

} // namespace ubisum::handlers
