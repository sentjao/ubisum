#pragma once
#include "core/loop/IWakeSignal.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>

namespace ubisum::fakes {

// Multi-threaded: a latch flag + condition variable, the predicate checked
// under the mutex (without it: the lost-wake-up race, spec 5.1). The deadline
// is ignored except as a bounded wait, so a test never hangs.
class HostWakeSignal : public IWakeSignal {
public:
    // The bounded wait keeps a broken test from hanging forever. A test that
    // checks a ring was NOT lost passes a long bound and reads wokeByRing: a
    // short bound would hide a lost ring (review-3).
    explicit HostWakeSignal(std::chrono::milliseconds bound = std::chrono::milliseconds(200))
        : bound_(bound)
    {
    }
    void ring() override {
        { std::lock_guard<std::mutex> g(m_); rung_ = true; }
        cv_.notify_one();
    }
    void waitUntil(std::optional<uint64_t>) override {
        std::unique_lock<std::mutex> g(m_);
        waiting = true;
        wokeByRing = cv_.wait_for(g, bound_, [&] { return rung_; });
        waiting = false;
        rung_ = false;  // Taken by this same call (rule 2).
    }
    std::atomic<bool> waiting{false};
    std::atomic<bool> wokeByRing{false};
private:
    std::chrono::milliseconds bound_;
    std::mutex m_;
    std::condition_variable cv_;
    bool rung_ = false;
};

} // namespace ubisum::fakes
