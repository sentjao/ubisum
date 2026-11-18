#pragma once
#include "core/Interface.h"
#include "core/RetainedState.h"
#include <optional>

namespace ubisum {

// Machine data that survives deep sleep but not a reset. On the board it is
// RTC memory: a write is an ordinary assignment and wears nothing, so the
// machine writes on every change.
class IRetainedStore : Interface {
public:
    virtual ~IRetainedStore() = default;

    virtual void save(const RetainedState& r) = 0;

    // Empty if nothing was saved since power-on.
    virtual std::optional<RetainedState> load() const = 0;
};

} // namespace ubisum
