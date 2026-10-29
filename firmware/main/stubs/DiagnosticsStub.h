// Temporary: removed when the diagnostics service lands.
#pragma once
#include "core/IDiagnostics.h"
#include "core/ILog.h"

namespace ubisum {

// The counters in the log only.
class DiagnosticsStub : public IDiagnostics {
public:
    explicit DiagnosticsStub(ILog& log) : log_(log) {}

    void increment(Counter c) override { log_.debug(kTag, "+1 %s", counterName(c)); }
    void addTimeInState(State, uint64_t) override {}

private:
    static constexpr const char* kTag = "counters";
    ILog& log_;
};

} // namespace ubisum
