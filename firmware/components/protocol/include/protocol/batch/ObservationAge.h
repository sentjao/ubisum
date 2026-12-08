#pragma once
#include "protocol/batch/Moment.h"
#include <cstdint>
#include <optional>

namespace ubisum::batch {

// How old an observation is when an item is created, in seconds. Inside one
// boot_epoch from the monotonic clock, whether or not the clock of day is
// known; across epochs from the two UTC times. Nothing when neither gives a
// valid duration: a UTC missing on either side, or a difference that is
// negative or above UINT32_MAX (the clocks disagree). Never clamped, never a
// made-up 0: an old observation must not look current.
class ObservationAge {
public:
    ObservationAge() = delete;

    static std::optional<uint32_t> seconds(const Moment& observed, const Moment& itemCreated);
};

} // namespace ubisum::batch
