#pragma once
#include "core/ILog.h"
#include "core/assembly/ICoreTrace.h"

namespace ubisum {

// The core's trace in the log at the debug level: every fault the core records
// and every event the loop hands to the machine.
class LogCoreTrace : public ICoreTrace {
public:
    explicit LogCoreTrace(ILog& log) : log_(log) {}

    void faultRecorded(FaultKind kind, uint16_t detail) override;
    void handling(EventType eventType, State state, Movement movement, PowerMode power) override;

private:
    ILog& log_;
};

} // namespace ubisum
