#pragma once
#include "core/IClock.h"
#include "core/assembly/ICoreTrace.h"
#include "core/loop/ActivityRegistry.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/Breadcrumb.h"
#include "core/loop/CriticalSection.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/FaultRecorder.h"
#include "core/loop/ForcedSleepState.h"
#include "core/loop/IBreadcrumb.h"
#include "core/loop/IChipStartReasons.h"
#include "core/loop/ICrashCounterStore.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IGateSync.h"
#include "core/loop/ILock.h"
#include "core/loop/IPortLock.h"
#include "core/loop/IRandomSource.h"
#include "core/loop/IRecordLifeCounter.h"
#include "core/loop/ITaskIdentity.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/SleepGate.h"
#include "core/loop/TimerService.h"
#include "core/loop/TimerTable.h"
#include "core/loop/TimerTableData.h"
#include "core/loop/TypeSetPort.h"
#include "core/loop/ports/BindingPort.h"
#include "core/loop/ports/FaultEventPort.h"
#include "core/loop/ports/KeySearchPort.h"
#include "core/loop/ports/MotionPort.h"
#include "core/loop/ports/OtaPort.h"
#include "core/loop/ports/PowerPort.h"
#include "core/loop/ports/TamperPort.h"

namespace ubisum {

// The seams of the platform the lower layer of the core runs on. The board
// gives ESP-IDF implementations; the test rig gives fakes.
struct CorePlatform {
    IClock&             clock;
    IWakeSignal&        wake;
    IGateSync&          gateSync;
    ITaskIdentity&      tasks;
    IRecordLifeCounter& recordLives;
    IRandomSource&      random;
    IChipStartReasons&  chip;
    ICrashCounterStore& crashCounter;
    ICoreTrace&         trace;
};

// The memory that outlives one boot. On the board: RTC memory (the timer table,
// the forced-sleep mark) and RTC memory that is not even cleared by a reset
// (the fault record and its breadcrumb).
struct CoreMemory {
    TimerTableData&  timerTable;
    ForcedSleepData& forcedSleep;
    FaultRecordData& faultRecord;
    Breadcrumb&      breadcrumb;
};

// One lock per guarded thing: the registry, the timer table, each port buffer,
// the fault record. Each is a separate object of the platform.
struct CoreLocks {
    ILock&            registry;
    ILock&            timers;
    IPortLock&        timerPort;
    IPortLock&        binding;
    IPortLock&        motion;
    IPortLock&        keySearch;
    IPortLock&        tamperA;
    IPortLock&        tamperB;
    IPortLock&        charge;
    IPortLock&        externalPower;
    IPortLock&        ota;
    ICriticalSection& faultRecord;
};

// The lower layer of the core: everything the services are built on. The
// ports the sources put their events into, the registry of operations, the
// sleep gate, the timer service and the fault record. The walk over the ports
// is the upper layer's (LoopPorts): the command processor in it reads the
// machine.
//
// Built first. The composition root then builds the services from it, and
// the upper layer (CoreAssembly) last, from both. Nothing here needs a
// service, so there is no cycle. Constructors only store references; the
// start order lives in CoreAssembly::start().
class CoreInfrastructure {
public:
    CoreInfrastructure(const CorePlatform& platform, const CoreMemory& memory, const CoreLocks& locks);

    CoreInfrastructure(const CoreInfrastructure&) = delete;
    CoreInfrastructure& operator=(const CoreInfrastructure&) = delete;

    const CorePlatform& platform() const { return platform_; }
    const CoreMemory&   memory() const { return memory_; }

    // What a service with operations is built with.
    const ActivityDeps& activityDeps() const { return activityDeps_; }

    ActivityRegistry& registry() { return registry_; }
    SleepGate&        gate() { return gate_; }
    TimerService&     timers() { return timers_; }
    TypeSetPort&      timerPort() { return timerPort_; }
    FaultRecorder&    faultRecord() { return faultRecord_; }

    // Every fault the core records goes through here: into the fault record,
    // then to the trace.
    IFaultSink&  faultSink() { return faultSink_; }
    // The loop's breadcrumb: the fault record's, then the trace.
    IBreadcrumb& breadcrumb() { return breadcrumb_; }

    // The ports of the sources, each behind its narrow interface.
    BindingPort&    bindingPort() { return bindingPort_; }
    MotionPort&     motionPort() { return motionPort_; }
    KeySearchPort&  keySearchPort() { return keySearchPort_; }
    TamperPort&     tamperPort() { return tamperPort_; }
    PowerPort&      powerPort() { return powerPort_; }
    OtaPort&        otaPort() { return otaPort_; }
    FaultEventPort& faultPort() { return faultPort_; }

private:
    // The fault record first takes the fault, then the trace is told.
    class TracedFaultSink : public IFaultSink {
    public:
        TracedFaultSink(IFaultSink& record, ICoreTrace& trace) : record_(record), trace_(trace) {}
        void record(FaultKind kind, uint16_t detail) override;

    private:
        IFaultSink& record_;
        ICoreTrace& trace_;
    };

    // The breadcrumb is written ahead, then the trace is told.
    class TracedBreadcrumb : public IBreadcrumb {
    public:
        TracedBreadcrumb(IBreadcrumb& crumb, ICoreTrace& trace) : crumb_(crumb), trace_(trace) {}
        void beginHandling(EventType eventType, State state, Movement movement, PowerMode power) override;
        void endHandling() override;

    private:
        IBreadcrumb& crumb_;
        ICoreTrace&  trace_;
    };

    // Copies: the arguments are usually temporaries.
    const CorePlatform platform_;
    const CoreMemory   memory_;
    const CoreLocks    locks_;

    // In construction order: everything below is built from what is above.
    FaultEventPort   faultPort_;
    FaultRecorder    faultRecord_;
    TracedFaultSink  faultSink_;
    TracedBreadcrumb breadcrumb_;
    ActivityRegistry registry_;
    SleepGate        gate_;
    TypeSetPort      timerPort_;
    TimerService     timers_;
    ActivityDeps     activityDeps_;

    // The sources' ports.
    BindingPort    bindingPort_;
    MotionPort     motionPort_;
    KeySearchPort  keySearchPort_;
    TamperPort     tamperPort_;
    PowerPort      powerPort_;
    OtaPort        otaPort_;
};

} // namespace ubisum
