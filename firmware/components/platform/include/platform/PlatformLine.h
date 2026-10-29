#pragma once
#include "core/ILog.h"
#include "esp_err.h"

namespace ubisum {

// The first line of every start, before the core starts: the source of the
// slow RTC clock (the monotonic clock runs on it), the running partition, and
// whether NVS opened.
void logPlatformLine(ILog& log, esp_err_t nvsStatus);

} // namespace ubisum
