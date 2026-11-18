#pragma once
#include <cstdint>
#include <type_traits>

namespace ubisum {

// Machine data that survives deep sleep but not a reset (IRetainedStore; on
// the board, RTC memory). Not in the NVS snapshot: it changes on every
// transition, and flash would wear out.
struct RetainedState {
    uint64_t stateEnteredUs        = 0;      // For the time-in-state counter.
    uint64_t lastKeyConfirmedUs    = 0;      // Last time a key answered.
    bool     lastKeyConfirmedValid = false;

    friend bool operator==(const RetainedState&, const RetainedState&) = default;
};
static_assert(std::is_trivially_copyable_v<RetainedState>);

} // namespace ubisum
