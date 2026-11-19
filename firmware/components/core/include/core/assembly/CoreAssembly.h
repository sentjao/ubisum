#pragma once
#include "core/IBindingView.h"
#include "core/IConfigIntake.h"
#include "core/IOtaIntake.h"
#include "core/LoadResult.h"
#include "core/MachineSnapshot.h"
#include "core/Services.h"
#include "core/StateMachine.h"
#include "core/assembly/CoreInfrastructure.h"
#include "core/assembly/LoopPorts.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/CrashGuard.h"
#include "core/loop/EventLoop.h"
#include "core/loop/ForcedSleepPlanner.h"
#include "core/loop/ForcedSleepState.h"
#include "core/loop/IExternalPower.h"
#include "core/loop/IRadioPower.h"
#include "core/loop/IReplyDelivery.h"
#include "core/loop/IWatchdog.h"
#include "core/loop/LastSleepCheck.h"
#include "core/loop/RegularSleepPlanner.h"
#include "core/loop/SleepPlan.h"
#include "core/loop/StartFacts.h"
#include "core/loop/StartFactsReader.h"
#include <optional>
#include <span>

namespace ubisum {

// The seams the loop needs besides the lower layer: the loop's own, and where
// the command processor hands SET_CONFIG's and OTA's data over.
struct LoopSeams {
    IExternalPower& externalPower;
    IWatchdog&      watchdog;
    IRadioPower&    radio;
    IReplyDelivery& delivery;
    IConfigIntake&  configIntake;
    IOtaIntake&     otaIntake;
};

// The upper layer of the core: the state machine, the ports the loop walks
// with the command processor among them, both sleep planners, the event loop
// and the last check before sleep. Built last, from the lower
// layer and the services the composition root built on it.
//
// start() is the single place of the start order. The board's app_main and
// the test rig build this same class, so the order the tests check is the
// order the board runs.
class CoreAssembly {
public:
    // `binding`: asked once at the start, before the services start.
    // `services`: the services with operations, in the order they start. The
    // array is the caller's and must outlive this object.
    CoreAssembly(CoreInfrastructure& infra, const Services& machineServices, const LoopSeams& seams,
                 const IBindingView& binding, std::span<ActivitySource* const> services);

    CoreAssembly(const CoreAssembly&) = delete;
    CoreAssembly& operator=(const CoreAssembly&) = delete;

    // The start order, up to the first pass of the loop:
    //   1. the facts of this start, read once, and a line with them in the log
    //      before any decision: in a fault loop it is the line most needed;
    //   2. the fault record (every source of faults starts after it); a line
    //      with the breadcrumb, when a hang left one;
    //   3. the crash guard: counts the fault, writes the count if it changed;
    //      on a fault loop the start ends here with the safe-mode plan, and
    //      the snapshot is not read: the radio is switched off, the pause
    //      grows with the faults in a row, the forced-sleep mark is set last;
    //   4. the snapshot is read and the path chosen: the recovery path after
    //      a chip reset, or when the snapshot holds no usable position;
    //      otherwise the deep-sleep wake goes on where it slept. No snapshot
    //      on a bound device is a lost snapshot and is recorded as one;
    //   5. on the recovery path, the timer table is cleared and the
    //      forced-sleep mark taken off;
    //   6. the services, in the given order, each told the path and the wake;
    //   7. the timer service, last among the services: it hands expired jobs
    //      to their owners, which must be running by then;
    //   8. on the recovery path, the flag of the fault port is taken off: the
    //      faults recorded so far go with the HELLO, as the restore arms no
    //      report;
    //   9. the state machine, from the snapshot, started as the path says;
    //  10. on the wake path, an urgent fault the sleep cut off is told again.
    //
    // A plan back means safe mode: the caller puts the device to sleep at
    // once and the loop never runs. No plan: run the loop.
    std::optional<SleepPlan> start();

    const StartFacts& startFacts() const { return facts_; }
    const CrashGuard& crashGuard() const { return crashGuard_; }

    StateMachine&        machine() { return machine_; }
    LoopPorts&           loopPorts() { return loopPorts_; }
    EventLoop&           loop() { return loop_; }
    LastSleepCheck&      lastSleepCheck() { return lastSleepCheck_; }
    ForcedSleepState&    forcedSleepState() { return forcedSleepState_; }
    ForcedSleepPlanner&  forcedPlanner() { return forcedPlanner_; }
    RegularSleepPlanner& regularPlanner() { return regularPlanner_; }

private:
    CoreInfrastructure&                    infra_;
    const Services                         machineServices_;   // A copy: the argument is usually a temporary.
    const LoopSeams                        seams_;
    const IBindingView&                    binding_;
    const std::span<ActivitySource* const> services_;

    ForcedSleepState    forcedSleepState_;
    StartFactsReader    startFactsReader_;
    CrashGuard          crashGuard_;
    StartFacts          facts_;
    StateMachine        machine_;
    LoopPorts           loopPorts_;   // After the machine: the command processor reads it.
    ForcedSleepPlanner  forcedPlanner_;
    RegularSleepPlanner regularPlanner_;
    EventLoop           loop_;
    LastSleepCheck      lastSleepCheck_;

    void logStartFacts();
    void logBreadcrumbAtReset();
    void logCrashGuard(const CrashGuardDecision& decision);
    SleepPlan enterSafeMode();
    bool isRecoveryPath(const LoadResult<MachineSnapshot>& snapshot) const;
};

} // namespace ubisum
