#pragma once
#include "core/ICommandReply.h"
#include "core/Timers.h"
#include "core/Types.h"
#include <cassert>
#include <cstdint>
#include <type_traits>

namespace ubisum {

// Event kinds (spec 5.2, section 5.1). An event carries a fact, not an order.
enum class EventType : uint8_t {
    BindingComplete,       // Bound to the owner.
    MotionStarted,         // Confirmed movement started.
    MotionStopped,         // Movement stopped.
    MovementAllowed,       // The key service found a key; see auth().
    MovementUnverifiable,  // The key service cannot search; see authOp().
    TamperA,               // Antenna loop A broken (confirmed).
    TamperB,               // Antenna loop B broken (confirmed).
    Timer,                 // A timer fired; see timer().
    BatteryReserve,        // Charge below the reserve: freeze.
    BatteryRecovered,      // Voltage back above the reserve plus hysteresis.
    OtaFinished,           // The update service is done; see ota().
    CmdStolen,             // Cloud commands; see cmdSeq().
    CmdCloseIncident,      // See also incidentId().
    CmdSetConfig,
    CmdOta,
    // External power (USB) plugged in / pulled out (decision H1). Not for the
    // machine -- Ign in every position and mode; they only wake the loop so
    // that the sleep policy plans again (setup on external power stays awake).
    // They do not leave Depleted: only BatteryRecovered does, by the charge.
    ExternalPowerConnected,
    ExternalPowerDisconnected,
    // A program fault was written to the fault record (spec change Ch3 10.3).
    // The fault port is a flag: several faults merge into one event, and the
    // cell asks the record what it holds (IFaultBacklog).
    FaultRecorded,
    CmdCloseStolen,        // The owner closes a declared theft; see incidentId().
    // The command processor could not hand a command over: unknown, or its
    // body is not valid. It comes in the command's place; see refusal().
    CmdRefused,
    // New values go to the end only, and update kEventTypeCount below.
    // There is no factory reset command: the server must not be able to
    // disarm the device. A full wipe is a workshop operation on the board.
};

constexpr const char* eventName(EventType e) {
    switch (e) {
        case EventType::BindingComplete:      return "BindingComplete";
        case EventType::MotionStarted:        return "MotionStarted";
        case EventType::MotionStopped:        return "MotionStopped";
        case EventType::MovementAllowed:      return "MovementAllowed";
        case EventType::MovementUnverifiable: return "MovementUnverifiable";
        case EventType::TamperA:              return "TamperA";
        case EventType::TamperB:              return "TamperB";
        case EventType::Timer:                return "Timer";
        case EventType::BatteryReserve:       return "BatteryReserve";
        case EventType::BatteryRecovered:     return "BatteryRecovered";
        case EventType::OtaFinished:          return "OtaFinished";
        case EventType::CmdStolen:            return "CmdStolen";
        case EventType::CmdCloseIncident:     return "CmdCloseIncident";
        case EventType::CmdSetConfig:         return "CmdSetConfig";
        case EventType::CmdOta:               return "CmdOta";
        case EventType::ExternalPowerConnected:    return "ExternalPowerConnected";
        case EventType::ExternalPowerDisconnected: return "ExternalPowerDisconnected";
        case EventType::FaultRecorded:             return "FaultRecorded";
        case EventType::CmdCloseStolen:            return "CmdCloseStolen";
        case EventType::CmdRefused:                return "CmdRefused";
    }
    return "?";
}

inline constexpr size_t kEventTypeCount = static_cast<size_t>(EventType::CmdRefused) + 1;

// See kStateReasonCount: a forgotten count update fails the build.
static_assert(eventName(static_cast<EventType>(kEventTypeCount))[0] == '?',
              "kEventTypeCount is out of date");

// Result of a key search: which search, which kind of key, which key.
struct AuthResult {
    AuthOp  op;
    KeyKind kind;
    KeyId   keyId;
};

// A timer notice: "look into the timer table for this type" (decision G14).
// It carries no arming number; the machine consumes the entry first (H2).
struct TimerFired {
    TimerType type;
};

// A command that names an incident: its number and the incident's.
struct IncidentCommand {
    CmdSeq     seq;
    IncidentId incident;
};

// A command the processor refused: its number and why.
struct RefusedCommand {
    CmdSeq         seq;
    CommandRefusal refusal;
};

// An event is a small value type: it is copied into the event queue and never
// allocated on the heap. Events are created only through the factories, which
// set the type and its data together, so an event can never claim one type
// while carrying the data of another. The type cannot be changed later.
class Event {
public:
    static Event createBindingComplete()           { return Event(EventType::BindingComplete); }
    static Event createMotionStarted()             { return Event(EventType::MotionStarted); }
    static Event createMotionStopped()             { return Event(EventType::MotionStopped); }
    static Event createTamperA()                   { return Event(EventType::TamperA); }
    static Event createTamperB()                   { return Event(EventType::TamperB); }
    static Event createBatteryReserve()            { return Event(EventType::BatteryReserve); }
    static Event createBatteryRecovered()          { return Event(EventType::BatteryRecovered); }
    static Event createExternalPowerConnected()    { return Event(EventType::ExternalPowerConnected); }
    static Event createExternalPowerDisconnected() { return Event(EventType::ExternalPowerDisconnected); }
    static Event createFaultRecorded()             { return Event(EventType::FaultRecorded); }

    static Event createMovementAllowed(AuthOp op, KeyKind kind, KeyId keyId) {
        Event e(EventType::MovementAllowed);
        e.data_.auth = AuthResult{op, kind, keyId};
        return e;
    }
    static Event createMovementUnverifiable(AuthOp op) {
        Event e(EventType::MovementUnverifiable);
        e.data_.authOp = op;
        return e;
    }
    static Event createTimer(TimerType type) {
        Event e(EventType::Timer);
        e.data_.timer = TimerFired{type};
        return e;
    }
    static Event createOtaFinished(OtaOutcome outcome) {
        Event e(EventType::OtaFinished);
        e.data_.ota = outcome;
        return e;
    }
    // type must be CmdStolen, CmdSetConfig or CmdOta: the commands that carry
    // nothing but their number.
    static Event createCommand(EventType type, CmdSeq seq) {
        Event e(type);
        assert(e.isCommand() && !e.namesIncident() && type != EventType::CmdRefused);
        e.data_.cmdSeq = seq;
        return e;
    }
    static Event createCloseIncident(CmdSeq seq, IncidentId incident) {
        Event e(EventType::CmdCloseIncident);
        e.data_.incidentCommand = IncidentCommand{seq, incident};
        return e;
    }
    static Event createCloseStolen(CmdSeq seq, IncidentId incident) {
        Event e(EventType::CmdCloseStolen);
        e.data_.incidentCommand = IncidentCommand{seq, incident};
        return e;
    }
    static Event createRefused(CmdSeq seq, const CommandRefusal& refusal) {
        Event e(EventType::CmdRefused);
        e.data_.refusedCommand = RefusedCommand{seq, refusal};
        return e;
    }

    EventType type() const { return type_; }

    bool isCommand() const {
        switch (type_) {
            case EventType::CmdStolen:
            case EventType::CmdCloseIncident:
            case EventType::CmdSetConfig:
            case EventType::CmdOta:
            case EventType::CmdCloseStolen:
            case EventType::CmdRefused:
                return true;
            case EventType::BindingComplete:
            case EventType::MotionStarted:
            case EventType::MotionStopped:
            case EventType::MovementAllowed:
            case EventType::MovementUnverifiable:
            case EventType::TamperA:
            case EventType::TamperB:
            case EventType::Timer:
            case EventType::BatteryReserve:
            case EventType::BatteryRecovered:
            case EventType::OtaFinished:
            case EventType::ExternalPowerConnected:
            case EventType::ExternalPowerDisconnected:
            case EventType::FaultRecorded:
                return false;
        }
        return false;
    }

    // CmdCloseIncident and CmdCloseStolen.
    bool namesIncident() const {
        return type_ == EventType::CmdCloseIncident || type_ == EventType::CmdCloseStolen;
    }

    bool isAuthResult() const {
        return type_ == EventType::MovementAllowed || type_ == EventType::MovementUnverifiable;
    }

    // Accessors check the type: reading an inactive union member is undefined
    // behaviour in C++.
    const AuthResult& auth() const {
        assert(type_ == EventType::MovementAllowed);
        return data_.auth;
    }
    // The search number of either key-search result.
    AuthOp authOp() const {
        assert(isAuthResult());
        return type_ == EventType::MovementAllowed ? data_.auth.op : data_.authOp;
    }
    TimerFired timer() const {
        assert(type_ == EventType::Timer);
        return data_.timer;
    }
    CmdSeq cmdSeq() const {
        assert(isCommand());
        if (namesIncident())
            return data_.incidentCommand.seq;
        if (type_ == EventType::CmdRefused)
            return data_.refusedCommand.seq;
        return data_.cmdSeq;
    }
    // The incident a close command names.
    IncidentId incidentId() const {
        assert(namesIncident());
        return data_.incidentCommand.incident;
    }
    const CommandRefusal& refusal() const {
        assert(type_ == EventType::CmdRefused);
        return data_.refusedCommand.refusal;
    }
    OtaOutcome ota() const {
        assert(type_ == EventType::OtaFinished);
        return data_.ota;
    }

    // Same type and same data; compares only the active member.
    friend bool operator==(const Event& a, const Event& b);

private:
    explicit Event(EventType t) : type_(t) { data_.cmdSeq = 0; }

    EventType type_;
    union Data {
        AuthResult      auth;             // MovementAllowed
        AuthOp          authOp;           // MovementUnverifiable
        TimerFired      timer;            // Timer
        CmdSeq          cmdSeq;           // CmdStolen, CmdSetConfig, CmdOta
        IncidentCommand incidentCommand;  // CmdCloseIncident, CmdCloseStolen
        RefusedCommand  refusedCommand;   // CmdRefused
        OtaOutcome      ota;              // OtaFinished
    } data_;
};

static_assert(std::is_trivially_copyable_v<Event>);
static_assert(sizeof(Event) <= 16);


} // namespace ubisum
