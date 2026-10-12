#pragma once
#include "core/IClock.h"
#include <cstdint>

namespace ubisum {

// Управляемые часы для тестов: время не идёт само, его двигают вручную.
class FakeClock : public IClock {
public:
    uint64_t nowMonotonicUs() const override { return now_; }
    void advanceUs(uint64_t us) { now_ += us; }
    void advanceMs(uint64_t ms) { now_ += ms * 1000ULL; }
private:
    uint64_t now_ = 0;
};

} // namespace ubisum
