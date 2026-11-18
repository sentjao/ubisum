#pragma once
#include "core/Diagnostics.h"
#include "core/IDiagnostics.h"
#include "core/Types.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace ubisum::fakes {

class FakeDiagnostics : public IDiagnostics {
public:
    void increment(Counter c) override { ++counts[static_cast<size_t>(c)]; }
    void addTimeInState(State s, uint64_t us) override { timeInState[static_cast<size_t>(s)] += us; }
    uint32_t operator[](Counter c) const { return counts[static_cast<size_t>(c)]; }
    std::array<uint32_t, kCounterCount> counts{};
    std::array<uint64_t, 6> timeInState{};
};

} // namespace ubisum::fakes
