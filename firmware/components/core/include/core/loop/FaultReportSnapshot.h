#pragma once
#include "core/loop/FaultRecordData.h"
#include <cstdint>

namespace ubisum {

// What a report carries, copied out in one step under the recorder's critical
// section (Ch3 11.3): every frozen row -- the new ones and those still waiting
// for an ack -- and the frozen accumulators. Encoding and sending happen after.
struct FaultReportSnapshot {
    uint32_t          recordId = 0;
    uint8_t           rowCount = 0;
    FaultRow          rows[kFaultRowCount] = {};  // The first rowCount are used.
    uint32_t          accumulatorsId = 0;         // 0: the report carries no accumulators.
    FaultAccumulators accumulators;
    uint32_t          degradedMaskId = 0;         // 0: no service gave up without a row.
    uint32_t          degradedMask = 0;           // Every such service not yet acknowledged.
};

} // namespace ubisum
