// Temporary: removed when the tamper loops service lands.
#pragma once
#include "core/ILog.h"
#include "core/ITamperMonitor.h"

namespace ubisum {

class TamperMonitorStub : public ITamperMonitor {
public:
    explicit TamperMonitorStub(ILog& log) : log_(log) {}

    void retireBrokenLoops() override { log_.info("tamper", "would retire the broken loops"); }

private:
    ILog& log_;
};

} // namespace ubisum
