#pragma once
#include "core/Interface.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// The time of day, and how long ago it came from the server.
struct UtcTime {
    int64_t  unixS    = 0;   // Seconds since 1970-01-01 UTC.
    uint32_t syncAgeS = 0;   // Seconds since the server gave the time.
};

// The time of day, next to the monotonic clock. Only the server sets it: the
// device has no other source. Until the first sound reply after a start it
// is unknown, and an item then carries no time of day.
class IUtcClock : Interface {
public:
    virtual ~IUtcClock() = default;

    // The server's time from a sound reply, already checked against the floor.
    virtual void setFromServer(int64_t unixS) = 0;

    // The time now, or nothing when it is unknown.
    virtual std::optional<UtcTime> now() const = 0;
};

} // namespace ubisum
