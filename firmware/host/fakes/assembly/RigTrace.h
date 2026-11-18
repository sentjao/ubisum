#pragma once
#include "core/Event.h"
#include "core/Types.h"
#include "core/assembly/ICoreTrace.h"
#include "core/loop/FaultKind.h"
#include "loop/FakeBreadcrumb.h"
#include "loop/FakeFaultSink.h"
#include <cstdint>

namespace ubisum::fakes {

// The core's trace, laid onto the fakes the tests look at: the faults the core
// recorded into `faults` (kept there, not passed on again: the fault record
// already has them), each handled event into `crumb` and its hooks.
class RigTrace : public ICoreTrace {
public:
    RigTrace(FakeFaultSink& faults, FakeBreadcrumb& crumb) : faults_(faults), crumb_(crumb) {}
    void faultRecorded(FaultKind kind, uint16_t detail) override { faults_.keep(kind, detail); }
    void handling(EventType t, State s, Movement m, PowerMode p) override { crumb_.beginHandling(t, s, m, p); }

private:
    FakeFaultSink&  faults_;
    FakeBreadcrumb& crumb_;
};

} // namespace ubisum::fakes
