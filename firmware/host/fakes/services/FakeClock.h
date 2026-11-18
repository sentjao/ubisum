#pragma once
#include "core/IClock.h"
#include <cstdint>

namespace ubisum::fakes {

// Time does not move by itself; tests move it.
class FakeClock : public IClock {
public:
    uint64_t nowMonotonicUs() const override { return now; }
    void advanceS(uint64_t s) { now += s * 1'000'000ULL; }
    uint64_t now = 1'000'000'000ULL;  // Not zero: catches "0 means unset" mistakes.
};

} // namespace ubisum::fakes
