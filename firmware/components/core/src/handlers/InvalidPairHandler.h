#pragma once
#include "IStateHandler.h"

namespace ubisum::handlers {

// A (State, Movement) pair outside spec 5.2, section 4.1: a bug.
class InvalidPairHandler final : public IStateHandler {
public:
    constexpr InvalidPairHandler() = default;
    void handle(Ctx& c, const Event& e) const override;
};

} // namespace ubisum::handlers
