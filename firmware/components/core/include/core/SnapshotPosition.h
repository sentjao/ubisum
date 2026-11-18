#pragma once
#include "core/Position.h"
#include "core/Types.h"

namespace ubisum {

// The position as the snapshot keeps it: the axes and the reasons, and the
// current incident, which is valid only together with them.
struct SnapshotPosition : Position {
    IncidentId incidentId = 0;   // Current incident; 0 - none.

    friend bool operator==(const SnapshotPosition&, const SnapshotPosition&) = default;
};

} // namespace ubisum
