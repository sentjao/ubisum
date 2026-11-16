#pragma once
#include "core/IClock.h"
#include "core/ICommPolicy.h"
#include "core/ICommandReply.h"
#include "core/IConfigStore.h"
#include "core/IDiagnostics.h"
#include "core/IFaultBacklog.h"
#include "core/ILog.h"
#include "core/IMotionSensor.h"
#include "core/IMovementAuthorization.h"
#include "core/IOta.h"
#include "core/IOutbox.h"
#include "core/IPositioning.h"
#include "core/IPowerStatus.h"
#include "core/IRetainedStore.h"
#include "core/ISnapshotStore.h"
#include "core/ITamperMonitor.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/IMachineTimers.h"

namespace ubisum {

// Every service the machine calls, so that its constructor takes one
// parameter instead of fifteen. Built once in the composition root.
struct Services {
    IClock&                 clock;
    ILog&                   log;
    IMachineTimers&         timers;
    ISnapshotStore&         snapshots;
    IRetainedStore&         retained;
    IOutbox&                outbox;
    IMotionSensor&          sensor;
    IMovementAuthorization& auth;
    ITamperMonitor&         tamper;
    IPositioning&           positioning;
    ICommandReply&          reply;
    IOta&                   ota;
    IConfigStore&           config;
    IPowerStatus&           power;
    IDiagnostics&           diagnostics;
    ICommPolicy&            policy;
    IFaultBacklog&          faults;   // The two questions about the fault record (A2b).
    IFaultSink&             faultSink;   // Where the machine reports its own program errors.
};

} // namespace ubisum
