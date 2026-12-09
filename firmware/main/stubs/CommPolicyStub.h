// Temporary: removed when the comm policy lands.
#pragma once
#include "core/ICommPolicy.h"
#include "sdkconfig.h"

namespace ubisum {

// Fixed intervals. In the debug build HEARTBEAT comes every few minutes, so
// that "sleep, wake, HEARTBEAT, sleep" is seen on the bench in minutes.
class CommPolicyStub : public ICommPolicy {
public:
    static constexpr uint64_t kMinuteUs = 60ULL * 1'000'000;
#if CONFIG_UBISUM_SHORT_HEARTBEAT
    static constexpr uint64_t kHeartbeatUs = CONFIG_UBISUM_HEARTBEAT_S * 1'000'000ULL;
#else
    static constexpr uint64_t kHeartbeatUs = 12 * 60 * kMinuteUs;
#endif
    static constexpr uint64_t kMovingUs = 30ULL * 1'000'000;
    static constexpr uint64_t kLadderUs[4] = {0, kMinuteUs, 10 * kMinuteUs, 60 * kMinuteUs};

    std::optional<uint64_t> gnssDelayUs(const CommContext& c) const override { return delay(c); }
    std::optional<uint64_t> incidentTxDelayUs(const CommContext& c) const override { return delay(c); }
    uint64_t heartbeatIntervalUs(const CommContext&) const override { return kHeartbeatUs; }

private:
    static std::optional<uint64_t> delay(const CommContext& c)
    {
        if (c.movement == Movement::Moving)
            return kMovingUs;
        if (c.incidentTxStep < 4)
            return kLadderUs[c.incidentTxStep];
        return std::nullopt;
    }
};

} // namespace ubisum
