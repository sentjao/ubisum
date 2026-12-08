#pragma once
#include <cstdint>

namespace ubisum::batch {

// The clock of day at one moment: seconds UTC since 1970 and how long ago the
// clock was last set from the server.
struct UtcTime {
    int64_t  unixS    = 0;
    uint32_t syncAgeS = 0;
};

} // namespace ubisum::batch
