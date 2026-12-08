#pragma once
#include "protocol/batch/UtcTime.h"
#include <cstdint>
#include <optional>

namespace ubisum::batch {

// When something happened, as the device knows it: the start's boot_epoch and
// the monotonic clock always, the clock of day only when it was known. A
// monotonic moment means something only inside its own epoch: the clock
// starts again at every chip reset.
struct Moment {
    uint32_t               bootEpoch   = 0;
    uint64_t               monotonicUs = 0;
    std::optional<UtcTime> utc;
};

} // namespace ubisum::batch
