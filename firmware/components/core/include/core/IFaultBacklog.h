#pragma once
#include "core/Interface.h"
#include "core/loop/FaultReportSnapshot.h"
#include <cstdint>
#include <span>

namespace ubisum {

// The fault record's backlog. The machine asks only its two questions (spec
// change Ch3 10.2-10.4): it decides only WHEN a fault report is due; the rows
// themselves are frozen, sent and acknowledged by the sending side, which
// alone calls freezeForReport() and markReported(). FaultRecorder implements
// it; the machine's unit tests inject a fake.
class IFaultBacklog : Interface {
public:
    virtual ~IFaultBacklog() = default;

    // There is something to report: any row, those sent and awaiting the
    // server's ack included, or an overflow.
    virtual bool hasOutstandingRows() const = 0;

    // A protection-degrading fault (a service gave up, safe mode) that no
    // report has carried yet. A degrading row already sent and awaiting its
    // ack does not count, so it cannot make every later fault urgent.
    virtual bool hasNewDegradingRows() const = 0;

    // The sending side, when it writes a fault report: freezes the live rows
    // and the counts, and copies out every frozen row still waiting for its
    // ack. The loop task only.
    virtual FaultReportSnapshot freezeForReport() = 0;

    // The server's fault_ack: removes the rows it names of this record life.
    // Another life and ids it does not know are ignored. The reply's line of
    // the loop's pass only.
    virtual void markReported(uint32_t recordId, std::span<const uint32_t> faultIds) = 0;
};

} // namespace ubisum
