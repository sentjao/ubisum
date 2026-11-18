#pragma once
#include "core/IClock.h"

#include <atomic>
#include <cstdint>
#include <functional>

namespace ubisum::fakes {

// The loop's clock: atomic, for the multi-threaded tests. Not named FakeClock:
// services/FakeClock.h has the machine's FakeClock, and a test of the whole
// assembly includes both headers.
class FakeLoopClock : public IClock {
public:
    std::atomic<uint64_t> now{0};
    // Optional: called after each read with the read's number (1, 2, ...), so a
    // test can move time BETWEEN two reads inside one call (P1, P3). The value
    // returned is the one before the hook ran.
    std::function<void(int)> afterRead;
    mutable std::atomic<int> reads{0};
    uint64_t nowMonotonicUs() const override
    {
        const uint64_t t = now.load();
        const int n = ++reads;
        if (afterRead)
        {
            afterRead(n);
        }
        return t;
    }
};

} // namespace ubisum::fakes
