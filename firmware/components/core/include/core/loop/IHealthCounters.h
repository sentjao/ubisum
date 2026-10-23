#pragma once
#include "core/Interface.h"
#include <cstdint>

namespace ubisum {

// Counters for the health report that are not faults: nothing broke, but the
// server needs them to tell a weak board from a bug of ours (review-3: the
// device counts honestly, the server diagnoses). FaultRecorder implements it
// next to IFaultSink, over the same RTC record; tests inject a fake.
class IHealthCounters : Interface {
public:
    virtual ~IHealthCounters() = default;

    // The guard warned an operation this late after its deadline: the loop was
    // busy or starved (P8). The report keeps the maximum of the period.
    virtual void noteGuardLateness(uint64_t lateUs) = 0;

    // The alarm found an entry that ripened between its lay-out and its re-arm
    // and rang the loop instead (P3). Grows on a board whose alarm is often early.
    virtual void noteRipenedUnnotified() = 0;
};

} // namespace ubisum
