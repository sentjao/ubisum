#pragma once
#include "core/Types.h"
#include "core/loop/FaultRecorder.h"
#include <optional>

namespace ubisum::batch {

// A fault report's content, taken when the batch is written: the rows the
// recorder froze for it, the breadcrumb after a hang reset, and the
// machine's position now.
struct FaultReportFacts {
    const FaultReportSnapshot*       snapshot = nullptr;
    std::optional<BreadcrumbAtReset> breadcrumb;  // Only after a watchdog or a panic.
    State                            state     = State::Setup;
    Movement                         movement  = Movement::Stopped;
    PowerMode                        powerMode = PowerMode::Normal;
    const char*                      fwVersion = nullptr;
};

} // namespace ubisum::batch
