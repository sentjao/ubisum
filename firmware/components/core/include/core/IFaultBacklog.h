#pragma once
#include "core/Interface.h"

namespace ubisum {

// What the machine may ask the fault record, and nothing more (spec change
// Ch3 10.2-10.4): the machine decides only WHEN a fault report is due; the
// rows themselves are frozen, sent and acknowledged by the sending side.
// FaultRecorder implements it; the machine's unit tests inject a fake.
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
};

} // namespace ubisum
