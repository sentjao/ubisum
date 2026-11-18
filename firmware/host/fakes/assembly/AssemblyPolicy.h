#pragma once
#include "core/ICommPolicy.h"
#include "services/FakeCommPolicy.h"
#include <cstdint>
#include <optional>

namespace ubisum::fakes {

// The comm policy of FakeCommPolicy.h with a settable HEARTBEAT interval.
class AssemblyPolicy : public ICommPolicy {
public:
    uint64_t heartbeatUs = FakeCommPolicy::kHeartbeatUs;
    std::optional<uint64_t> gnssDelayUs(const CommContext& c) const override { return base_.gnssDelayUs(c); }
    std::optional<uint64_t> incidentTxDelayUs(const CommContext& c) const override {
        return base_.incidentTxDelayUs(c);
    }
    uint64_t heartbeatIntervalUs(const CommContext&) const override { return heartbeatUs; }

private:
    FakeCommPolicy base_;
};

} // namespace ubisum::fakes
