#pragma once
#include "core/Types.h"

namespace ubisum {

// Whether deep sleep is allowed in a position (HLD section 6.3, decision F13,
// G5). A pure function of the axes plus external power. The axes are passed
// directly, like guardLimitsFor, to keep the loop off the StateMachine header.
bool deepSleepAllowed(State state, Movement movement, PowerMode power,
                      bool externalPower);

} // namespace ubisum
