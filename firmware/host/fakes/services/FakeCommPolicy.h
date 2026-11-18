#pragma once
#include "core/ICommPolicy.h"
#include "core/Types.h"
#include <cstdint>
#include <optional>

namespace ubisum::fakes {

// Comm policy with the HLD reference values (section 6.2): every 30 s on the
// move; a stopped incident goes up the ladder 0, +1, +10, +60 minutes.
class FakeCommPolicy : public ICommPolicy {
public:
    static constexpr uint64_t kMovingUs = 30'000'000ULL;
    static constexpr uint64_t kLadderUs[4] = {0, 60'000'000ULL, 600'000'000ULL, 3'600'000'000ULL};
    static constexpr uint64_t kHeartbeatUs = 12ULL * 3600 * 1'000'000;

    std::optional<uint64_t> gnssDelayUs(const CommContext& c) const override { return delay(c); }
    std::optional<uint64_t> incidentTxDelayUs(const CommContext& c) const override { return delay(c); }
    uint64_t heartbeatIntervalUs(const CommContext&) const override { return kHeartbeatUs; }

private:
    static std::optional<uint64_t> delay(const CommContext& c) {
        if (c.movement == Movement::Moving) return kMovingUs;
        if (c.incidentTxStep < 4) return kLadderUs[c.incidentTxStep];
        return std::nullopt;
    }
};

} // namespace ubisum::fakes
