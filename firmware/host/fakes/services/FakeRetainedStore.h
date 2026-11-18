#pragma once
#include "core/IRetainedStore.h"
#include "core/RetainedState.h"
#include <optional>

namespace ubisum::fakes {

// RTC memory: survives deep sleep, lost on a reset. Not journaled: the
// machine writes it on every transition, like a counter.
class FakeRetainedStore : public IRetainedStore {
public:
    void save(const RetainedState& r) override { stored = r; ++writes; }
    std::optional<RetainedState> load() const override { return stored; }
    void lose() { stored.reset(); }  // A reset.

    std::optional<RetainedState> stored;
    int writes = 0;
};

} // namespace ubisum::fakes
