#include "platform/LogCoreTrace.h"
#include "core/Types.h"

namespace ubisum {

void LogCoreTrace::faultRecorded(FaultKind kind, uint16_t detail)
{
    log_.warn("fault", "recorded %s, detail %u", faultName(kind), static_cast<unsigned>(detail));
}

void LogCoreTrace::handling(EventType eventType, State state, Movement movement, PowerMode power)
{
    log_.info("loop", "handle %s in %s/%s/%s", eventName(eventType), stateName(state), movementName(movement),
              powerModeName(power));
}

} // namespace ubisum
