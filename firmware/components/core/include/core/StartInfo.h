#pragma once
#include "core/ResetReason.h"

namespace ubisum {

struct StartInfo {
    StartKind     kind                 = StartKind::ColdOrReset;
    ResetReason   resetReason          = ResetReason::PowerOn;
    // Brownout resets in a row reached brownoutsBeforeSleep (counted by the
    // power service, HLD section 16.3).
    bool          brownoutLimitReached = false;
};

} // namespace ubisum
