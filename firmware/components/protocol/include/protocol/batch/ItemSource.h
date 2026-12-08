#pragma once
#include "core/Outbox.h"
#include "protocol/batch/FaultReportFacts.h"
#include "protocol/batch/KnownLocation.h"
#include "protocol/batch/Moment.h"
#include "protocol/batch/StatusFacts.h"

namespace ubisum::batch {

// One outbox item and what its body needs besides it. Each pointer is needed
// only by some types: status by the status reports (and the battery of
// INCIDENT_START), location by a status report in INCIDENT and by
// INCIDENT_START, faultReport by FAULT_REPORT.
struct ItemSource {
    const OutboxItem*       item        = nullptr;
    Moment                  created;
    const StatusFacts*      status      = nullptr;
    const KnownLocation*    location    = nullptr;
    const FaultReportFacts* faultReport = nullptr;
};

} // namespace ubisum::batch
