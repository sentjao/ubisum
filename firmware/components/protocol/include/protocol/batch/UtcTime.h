#pragma once
#include "core/IUtcClock.h"

namespace ubisum::batch {

// The clock of day at one moment: the core's own type, as the UTC clock gives it.
using UtcTime = ubisum::UtcTime;

} // namespace ubisum::batch
