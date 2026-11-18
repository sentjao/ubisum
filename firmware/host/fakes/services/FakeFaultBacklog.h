#pragma once
#include "core/IFaultBacklog.h"

namespace ubisum::fakes {

// The fault record as the machine sees it (IFaultBacklog): two answers the
// test sets. The real FaultRecorder answers in the assembly tests.
class FakeFaultBacklog : public IFaultBacklog {
public:
    bool outstanding = false;
    bool newDegrading = false;
    bool hasOutstandingRows() const override { return outstanding || newDegrading; }
    bool hasNewDegradingRows() const override { return newDegrading; }
};

} // namespace ubisum::fakes
