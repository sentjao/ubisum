#pragma once
#include "core/Interface.h"
#include "core/Types.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// What the comm policy needs from the machine. Charge and "how long without
// network" it takes from its own services (HLD section 6.2).
struct CommContext {
    State    state;
    Movement movement;
    uint8_t  incidentTxStep;  // Ladder step of a stopped incident.
};

// The comm policy: a pure function (HLD section 6.2).
class ICommPolicy : Interface {
public:
    virtual ~ICommPolicy() = default;

    // Delay of the next track point; empty - do not arm.
    virtual std::optional<uint64_t> gnssDelayUs(const CommContext& c) const = 0;

    // Delay of the next incident transmission; for a stopped incident, the
    // ladder step incidentTxStep. Empty after the last step.
    virtual std::optional<uint64_t> incidentTxDelayUs(const CommContext& c) const = 0;

    // HEARTBEAT interval (12 / 24 h).
    virtual uint64_t heartbeatIntervalUs(const CommContext& c) const = 0;
};

} // namespace ubisum
