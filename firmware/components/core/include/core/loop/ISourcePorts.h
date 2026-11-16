#pragma once
#include "core/Event.h"
#include "core/Interface.h"

namespace ubisum {

// The narrow ports of the event sources. Each source gets only its own port in
// its constructor: it cannot put another source's event, and finding the
// callers of motionStarted() finds its one sender. One method per event type,
// named after it; the event's data are the parameters. The source puts an
// event inside its own operation (ActivitySource::runOperation), so that the
// loop, once it sees the source idle, already sees the event.
//
// The port puts the event into its buffer and rings the loop; it never waits.
// The timer port is not here: its one writer, the timer service, is part of
// the loop and writes TypeSetPort directly.

class IBindingEvents : Interface {
public:
    virtual ~IBindingEvents() = default;
    virtual void bindingComplete() = 0;
};

class IMotionEvents : Interface {
public:
    virtual ~IMotionEvents() = default;
    virtual void motionStarted() = 0;
    virtual void motionStopped() = 0;
};

// One request, one answer: the answer to an older request is a source bug.
class IKeySearchEvents : Interface {
public:
    virtual ~IKeySearchEvents() = default;
    virtual void movementAllowed(AuthOp op, KeyKind kind, KeyId keyId) = 0;
    virtual void movementUnverifiable(AuthOp op) = 0;
};

class ITamperEvents : Interface {
public:
    virtual ~ITamperEvents() = default;
    virtual void tamperA() = 0;
    virtual void tamperB() = 0;
};

// The charge (reserve, recovered) and external power are each one state:
// the latest event replaces an earlier one not yet taken. At every
// measurement the power service compares the charge with the machine's power
// mode: Normal below the reserve threshold puts BatteryReserve, Depleted at or
// above the recovery threshold puts BatteryRecovered, anything else puts
// nothing -- between the two thresholds the mode stays as it is. So a
// replaced or lost event is put right by the next measurement.
class IPowerEvents : Interface {
public:
    virtual ~IPowerEvents() = default;
    virtual void batteryReserve() = 0;
    virtual void batteryRecovered() = 0;
    virtual void externalPowerConnected() = 0;
    virtual void externalPowerDisconnected() = 0;
};

class IOtaEvents : Interface {
public:
    virtual ~IOtaEvents() = default;
    virtual void otaFinished(OtaOutcome outcome) = 0;
};

// The command processor puts the next command only after the last one was
// handled: lastCommandHandled(). A command put before that is the
// processor's bug and is recorded as a source fault; the receipt still waits
// for the command put last.
class ICommandEvents : Interface {
public:
    virtual ~ICommandEvents() = default;
    virtual void cmdStolen(CmdSeq seq) = 0;
    virtual void cmdCloseIncident(CmdSeq seq, IncidentId incident) = 0;
    virtual void cmdSetConfig(CmdSeq seq) = 0;
    virtual void cmdOta(CmdSeq seq) = 0;
    virtual void cmdCloseStolen(CmdSeq seq, IncidentId incident) = 0;
    // In the place of a command it cannot hand over.
    virtual void cmdRefused(CmdSeq seq, const CommandRefusal& refusal) = 0;
    // The loop has handled the last command put, whatever the machine did
    // with it; true before the first one.
    virtual bool lastCommandHandled() const = 0;
};

// A flag, not a queue: several faults before the loop takes the flag become
// one FaultRecorded, and the machine asks the fault record what it holds.
class IFaultEvents : Interface {
public:
    virtual ~IFaultEvents() = default;
    virtual void faultRecorded() = 0;
};

} // namespace ubisum
