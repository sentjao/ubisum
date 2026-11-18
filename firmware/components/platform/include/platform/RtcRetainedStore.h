#pragma once
#include "core/IRetainedStore.h"
#include "core/RetainedState.h"

namespace ubisum {

// What the machine keeps through a deep sleep, with a mark that it was saved
// since the last reset. The bytes are app_main's, in RTC memory: initialized
// again on every start except a wake from deep sleep.
struct RetainedMemory {
    bool          saved = false;
    RetainedState state = {};
};

class RtcRetainedStore : public IRetainedStore {
public:
    explicit RtcRetainedStore(RetainedMemory& memory) : memory_(memory) {}

    void save(const RetainedState& r) override
    {
        memory_.state = r;
        memory_.saved = true;
    }
    std::optional<RetainedState> load() const override
    {
        if (!memory_.saved)
            return std::nullopt;
        return memory_.state;
    }

private:
    RetainedMemory& memory_;
};

} // namespace ubisum
