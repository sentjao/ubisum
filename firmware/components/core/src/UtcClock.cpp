#include "core/UtcClock.h"
#include <limits>

namespace ubisum {

namespace {

constexpr uint64_t kUsPerS = 1'000'000;

} // namespace

void UtcClock::setFromServer(int64_t unixS)
{
    state_.unixS       = unixS;
    state_.monotonicUs = clock_.nowMonotonicUs();
    state_.isSet       = true;
}

std::optional<UtcTime> UtcClock::now() const
{
    if (!state_.isSet)
        return std::nullopt;
    const uint64_t nowUs = clock_.nowMonotonicUs();
    // The monotonic clock goes back only with a power loss, which also clears
    // the state: a moment in the future is a state that cannot be trusted.
    if (nowUs < state_.monotonicUs)
        return std::nullopt;
    const uint64_t elapsedS = (nowUs - state_.monotonicUs) / kUsPerS;
    constexpr uint64_t kMaxAge = std::numeric_limits<uint32_t>::max();
    UtcTime time;
    time.unixS    = state_.unixS + static_cast<int64_t>(elapsedS);
    time.syncAgeS = static_cast<uint32_t>(elapsedS < kMaxAge ? elapsedS : kMaxAge);
    return time;
}

} // namespace ubisum
