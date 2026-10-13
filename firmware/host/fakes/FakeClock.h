#pragma once
#include "core/IClock.h"
#include <cstdint>

namespace ubisum {

// Test clock: time does not move by itself; tests advance it explicitly.
class FakeClock : public IClock {
public:
    uint64_t nowMonotonicUs() const override { return now_; }
    void advanceUs(uint64_t us) { now_ += us; }
    void advanceMs(uint64_t ms) { now_ += ms * 1000ULL; }
private:
    uint64_t now_ = 0;
};

} // namespace ubisum
