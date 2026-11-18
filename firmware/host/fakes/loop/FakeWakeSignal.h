#pragma once
#include "core/loop/IWakeSignal.h"
#include "loop/Log.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace ubisum::fakes {

// Single-threaded: counts rings, records each wait's moment, never blocks.
// A ring is latched like on the board: a ring before a wait ends that wait at
// once, and a ring raised inside onWait (a service task arming its job) can be
// taken by the driver, so it does not move time past a deadline it never saw.
class FakeWakeSignal : public IWakeSignal {
public:
    explicit FakeWakeSignal(Log* log = nullptr) : log_(log) {}
    std::atomic<int> ringCount{0};
    std::vector<std::optional<uint64_t>> waits;
    std::function<void()> onWait;   // runs inside waitUntil (e.g. advance the clock)
    void ring() override
    {
        ++ringCount;
        rung_ = true;
        if (log_)
        {
            log_->push_back("ring");
        }
    }
    void waitUntil(std::optional<uint64_t> wakeByUs) override
    {
        waits.push_back(wakeByUs);
        if (takeRing())
            return;   // A ring before the wait: the wait ends at once, no time passes.
        if (onWait)
        {
            onWait();
        }
        takeRing();   // A ring inside the wait has ended it; the next wait starts clean.
    }
    // True once per latched ring.
    bool takeRing()
    {
        const bool rung = rung_;
        rung_ = false;
        return rung;
    }
private:
    Log* log_;
    bool rung_ = false;
};

} // namespace ubisum::fakes
