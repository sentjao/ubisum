#pragma once
#include "core/IClock.h"
#include "core/IUtcClock.h"
#include "core/UtcClockState.h"

namespace ubisum {

// The time of day as the server's time plus the monotonic time since it was
// set. The monotonic clock drifts in deep sleep; the age tells the reader how
// far to trust the result.
class UtcClock : public IUtcClock {
public:
    UtcClock(const IClock& clock, UtcClockState& state) : clock_(clock), state_(state) {}

    void setFromServer(int64_t unixS) override;
    std::optional<UtcTime> now() const override;

private:
    const IClock&  clock_;
    UtcClockState& state_;
};

} // namespace ubisum
