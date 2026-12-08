#pragma once
#include "core/IFaultBacklog.h"
#include <cstdint>
#include <span>
#include <vector>

namespace ubisum::fakes {

// The fault record's backlog: two answers the test sets, and the
// acknowledgements it was given. The real FaultRecorder answers in the
// assembly tests.
class FakeFaultBacklog : public IFaultBacklog {
public:
    bool outstanding = false;
    bool newDegrading = false;
    bool hasOutstandingRows() const override { return outstanding || newDegrading; }
    bool hasNewDegradingRows() const override { return newDegrading; }
    FaultReportSnapshot freezeForReport() override
    {
        ++freezes;
        return snapshot;
    }
    void markReported(uint32_t recordId, std::span<const uint32_t> faultIds) override
    {
        ackedRecordId = recordId;
        ackedIds.assign(faultIds.begin(), faultIds.end());
        ++acks;
    }

    int                   freezes = 0;
    FaultReportSnapshot   snapshot;
    int                   acks = 0;
    uint32_t              ackedRecordId = 0;
    std::vector<uint32_t> ackedIds;
};

} // namespace ubisum::fakes
