#pragma once

namespace ubisum {

// Named timers (HLD section 5.2, E_TIMER).
enum class TimerId {
    None,
    Autosleep,     // Parked longer than autoSleepDelay.
    GrantRecheck,  // Periodic re-check of a cloud grant during a trip.
    Heartbeat,     // Periodic telemetry.
    Gnss,          // Next position fix during an incident.
};

// Event kinds (HLD section 5.2). An event carries a fact, not a command.
enum class EventType {
    BindingComplete,       // Device has been bound to its owner.
    MotionStarted,         // Confirmed movement started.
    MotionStopped,         // Confirmed movement stopped.
    MovementAllowed,       // Authorization chain: movement is allowed.
    MovementDenied,        // Authorization chain: movement is explicitly denied.
    MovementUnverifiable,  // Authorization chain: nobody could be asked. Treated as denied.
    PresenceLost,          // BLE connection to the token was lost.
    TamperA,               // Antenna loop A is broken.
    TamperB,               // Antenna loop B is broken.
    BatteryReserve,        // Battery dropped below the reserve threshold.
    Timer,                 // A named timer fired; see timer().
};

// An event is a small value type: it is copied into the event queue and
// never allocated on the heap (HLD section 19.1).
//
// Events are created only through the named factories below. A factory sets
// the type and its payload together, so an event can never claim one type
// while carrying the payload of another. The type cannot be changed later.
class Event {
public:
    static Event bindingComplete()      { return Event(EventType::BindingComplete); }
    static Event motionStarted()        { return Event(EventType::MotionStarted); }
    static Event motionStopped()        { return Event(EventType::MotionStopped); }
    static Event movementAllowed()      { return Event(EventType::MovementAllowed); }
    static Event movementDenied()       { return Event(EventType::MovementDenied); }
    static Event movementUnverifiable() { return Event(EventType::MovementUnverifiable); }
    static Event presenceLost()         { return Event(EventType::PresenceLost); }
    static Event tamperA()              { return Event(EventType::TamperA); }
    static Event tamperB()              { return Event(EventType::TamperB); }
    static Event batteryReserve()       { return Event(EventType::BatteryReserve); }

    static Event timer(TimerId id) {
        Event e(EventType::Timer);
        e.payload_.timer = id;
        return e;
    }

    EventType type() const { return type_; }

    // Which timer fired. TimerId::None for any event that is not a timer.
    TimerId timer() const {
        return type_ == EventType::Timer ? payload_.timer : TimerId::None;
    }

    bool isTamper() const {
        return type_ == EventType::TamperA || type_ == EventType::TamperB;
    }

private:
    explicit Event(EventType t) : type_(t) { payload_.timer = TimerId::None; }

    EventType type_;

    // Payload of the event. Only the member that matches type_ is valid;
    // it is read exclusively through the accessors above.
    union Payload {
        TimerId timer;
    } payload_;
};

// Two events are equal when they have the same type and the same payload.
bool operator==(const Event& a, const Event& b);
inline bool operator!=(const Event& a, const Event& b) { return !(a == b); }

const char* eventName(EventType e);

} // namespace ubisum
