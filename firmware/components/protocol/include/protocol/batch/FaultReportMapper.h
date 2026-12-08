#pragma once
#include "protocol.pb.h"
#include "protocol/batch/FaultReportFacts.h"

namespace ubisum::batch {

// The fault report from the rows the recorder froze for it. Each row's
// detail goes through FaultDetailMapper: internal numbers never leave raw.
class FaultReportMapper {
public:
    FaultReportMapper() = delete;

    // Answers false when there is nothing to report (no snapshot, or no row,
    // no accumulators and no degraded set): such a report is never written.
    static bool fill(const FaultReportFacts& facts, ubisum_device_protocol_v1_FaultReport& report);

private:
    static void fillRows(const FaultReportSnapshot& snapshot, ubisum_device_protocol_v1_FaultReport& report);
    static void fillDegraded(const FaultReportSnapshot& snapshot, ubisum_device_protocol_v1_DegradedServices& degraded);
    static void fillBreadcrumb(const BreadcrumbAtReset& crumb, ubisum_device_protocol_v1_FaultReport& report);
};

} // namespace ubisum::batch
