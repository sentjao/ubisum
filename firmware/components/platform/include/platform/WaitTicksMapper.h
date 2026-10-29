#pragma once
#include <cstdint>
#include <optional>

namespace ubisum {

// How many ticks the loop waits for a moment of the monotonic clock.
class WaitTicksMapper {
public:
    WaitTicksMapper() = delete;

    // `atUs`: the moment to wait for; none -- wait for ever. `tickUs`: the
    // length of a tick. `forever`: the tick count that means "for ever"
    // (portMAX_DELAY).
    //   - A moment not later than now: one tick. Compared before subtracting,
    //     so an unsigned difference never wraps.
    //   - Otherwise the difference rounded up to whole ticks: never wakes
    //     early by design; the caller checks the clock again on waking anyway.
    //   - A finite wait stays within [1, forever - 1]: 0 would mean "do not
    //     wait", `forever` would mean no end.
    static uint32_t ticks(uint64_t nowUs, std::optional<uint64_t> atUs, uint32_t tickUs, uint32_t forever);
};

} // namespace ubisum
