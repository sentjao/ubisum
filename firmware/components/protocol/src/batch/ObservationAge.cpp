#include "protocol/batch/ObservationAge.h"
#include <cstdint>
#include <limits>

namespace ubisum::batch {

std::optional<uint32_t> ObservationAge::seconds(const Moment& observed, const Moment& itemCreated)
{
    constexpr uint64_t kMax = std::numeric_limits<uint32_t>::max();
    if (observed.bootEpoch == itemCreated.bootEpoch)
    {
        // An observation made after the item is no age at all.
        if (itemCreated.monotonicUs < observed.monotonicUs)
            return std::nullopt;
        const uint64_t ageS = (itemCreated.monotonicUs - observed.monotonicUs) / 1'000'000;
        if (ageS > kMax)
            return std::nullopt;
        return static_cast<uint32_t>(ageS);
    }
    if (!observed.utc || !itemCreated.utc)
        return std::nullopt;
    if (itemCreated.utc->unixS < observed.utc->unixS)
        return std::nullopt;
    const uint64_t ageS = static_cast<uint64_t>(itemCreated.utc->unixS - observed.utc->unixS);
    if (ageS > kMax)
        return std::nullopt;
    return static_cast<uint32_t>(ageS);
}

} // namespace ubisum::batch
