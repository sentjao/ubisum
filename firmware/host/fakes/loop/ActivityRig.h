#pragma once
#include "core/loop/ActivityRegistry.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/SleepGate.h"
#include "loop/FakeFaultSink.h"
#include "loop/FakeGateSync.h"
#include "loop/FakeLoopClock.h"
#include "loop/FakeTaskIdentity.h"
#include "loop/FakeWakeSignal.h"
#include "loop/HostLock.h"

namespace ubisum::fakes {

// Everything an ActivitySource needs, wired for single-threaded tests: a fake
// gate sync (never blocks), a fake doorbell, a manual clock, the loop task = 1.
struct ActivityRig {
    FakeFaultSink    faults;
    HostLock         regLock;        // created before the registry that uses it (P6)
    ActivityRegistry reg{faults, faults, regLock};
    FakeGateSync     gateSync;
    FakeTaskIdentity tasks;          // id 1 = the loop task (it builds the gate)
    SleepGate        gate{gateSync, tasks};
    FakeWakeSignal   wake;
    FakeLoopClock        clock;
    ActivityDeps     deps{reg, gate, wake, clock};
};

} // namespace ubisum::fakes
