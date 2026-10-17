#pragma once
#include "core/Interface.h"

namespace ubisum {

// Positioning service (HLD section 12).
class IPositioning : Interface {
public:
    virtual ~IPositioning() = default;

    // Parking position: GNSS, cell tower on failure.
    virtual void captureParkingPoint() = 0;

    // Incident track point through the radio arbiter; queues POSITION.
    virtual void requestTrackPoint() = 0;

    // Stops a fix in progress. Contract: without a fix in progress it does
    // nothing. The machine calls it on every exit from Guard and does not
    // track whether a fix runs: a fix ends by itself, with no event.
    virtual void cancel() = 0;
};

} // namespace ubisum
