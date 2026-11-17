#pragma once
#include <cstddef>
#include <cstdint>

// Basic types of the state machine (state machine spec, part II, section 16).
// Everything here is trivially copyable: it travels by value through the event
// queue and into NVS, never through the heap (HLD section 19.1).

namespace ubisum {

// An outbox item's number: unique for ever, never reused, grows with gaps;
// 0 means "none". Handed out by the outbox (IOutbox::takeSeq()).
using ItemSeq = uint32_t;

// An incident's number: the number of its INCIDENT_START item, so it never
// repeats, not even after a lost snapshot or a re-binding. Compared only for
// equality; 0 means "none".
using IncidentId = ItemSeq;

// Numbers handed out by counters. Compared only for equality; 0 means "none".
using AuthOp     = uint32_t;  // One key search (spec 5.2, section 5.3).
using KeyId      = uint32_t;  // A key in the tracker's key list.

// The cloud's command number. Unlike the numbers above it is compared in
// order, unsigned: a number not above the last accepted one is a repeat. It
// is never 0 in a command -- the reply reader takes no command without a
// number -- it never wraps, and only a new binding starts it again.
using CmdSeq = uint32_t;

// Advances a number counter and returns the new number. On wrap-around the
// counter skips 0, because 0 means "none". 32 bits are enough: even ten
// numbers a second without a pause take about 13.6 years to wrap.
inline uint32_t nextId(uint32_t& counter) {
    if (++counter == 0) ++counter;
    return counter;
}

// The three axes of the machine's position (spec 5.2, sections 3, 4.1, 4.5).
enum class State : uint8_t {
    Setup,     // Not bound to an owner yet.
    Guard,     // Parked, deep sleep. The main mode.
    Check,     // Movement started; looking for a key.
    Trip,      // A key was found.
    Incident,  // Suspected theft.
    Service,   // Firmware update.
};

enum class Movement : uint8_t {
    Stopped,
    Moving,
    Stopped1Min,  // Incident only: stopped for at least a minute.
};

enum class PowerMode : uint8_t {
    Normal,
    Depleted,  // Not enough charge even to transmit: everything is frozen.
};

// Why the machine is in PowerMode::Depleted.
enum class DepletedCause : uint8_t {
    None,
    Reserve,    // Charge dropped below the reserve.
    Brownouts,  // A series of brownout resets.
    Unrestored, // Depleted, but the snapshot load could not say why.
};

enum class KeyKind : uint8_t { None, Token, Phone };

enum class Antenna : uint8_t { A, B };

// How a firmware update ended. Timeout comes from the OtaTimeout timer, the
// others from the update service.
enum class OtaOutcome : uint8_t {
    Success,
    Interrupted,
    Error,
    ServerRefused,
    NoProgress,
    Timeout,
};

// One enumeration for the reasons of all states (spec 5.2, section 4.2).
// The value is the bit number in StateReasons, so the order is part of the
// snapshot format: append only, never reorder.
enum class StateReason : uint8_t {
    Unbound,        // Setup
    Bound,          // Guard
    Boot,           // Guard
    TripEnded,      // Guard
    ShortMovement,  // Guard
    ClosedByOwner,  // Guard, Check
    OtaFailed,      // Guard
    Charged,        // Guard
    Motion,         // Check
    TripRecheck,    // Check
    Token,          // Trip
    Phone,          // Trip
    NoKey,          // Incident: no key was found
    Unverifiable,   // Incident: the key service cannot search at all
    TamperA,        // Incident: antenna loop A broken
    TamperB,        // Incident: antenna loop B broken
    Stolen,         // Incident: the owner reported a theft
    OtaCommand,     // Service
    Unrestored,     // Any state: a reason the snapshot load could not restore.
    // New values go to the end only, and update kStateReasonCount below.
};

constexpr const char* reasonName(StateReason r) {
    switch (r) {
        case StateReason::Unbound:       return "Unbound";
        case StateReason::Bound:         return "Bound";
        case StateReason::Boot:          return "Boot";
        case StateReason::TripEnded:     return "TripEnded";
        case StateReason::ShortMovement: return "ShortMovement";
        case StateReason::ClosedByOwner: return "ClosedByOwner";
        case StateReason::OtaFailed:     return "OtaFailed";
        case StateReason::Charged:       return "Charged";
        case StateReason::Motion:        return "Motion";
        case StateReason::TripRecheck:   return "TripRecheck";
        case StateReason::Token:         return "Token";
        case StateReason::Phone:         return "Phone";
        case StateReason::NoKey:         return "NoKey";
        case StateReason::Unverifiable:  return "Unverifiable";
        case StateReason::TamperA:       return "TamperA";
        case StateReason::TamperB:       return "TamperB";
        case StateReason::Stolen:        return "Stolen";
        case StateReason::OtaCommand:    return "OtaCommand";
        case StateReason::Unrestored:    return "Unrestored";
    }
    return "?";
}

inline constexpr size_t kStateReasonCount = static_cast<size_t>(StateReason::Unrestored) + 1;

// The value right after the counted ones must have no name. A new reason
// forces a name (switch without default); if the count was not updated,
// that name is found here and the build fails.
static_assert(reasonName(static_cast<StateReason>(kStateReasonCount))[0] == '?',
              "kStateReasonCount is out of date");

// Incident reasons fall into classes; the class decides how an incident may be
// closed (spec 5.2, section 4.3).
enum class ReasonClass : uint8_t {
    None,      // Not an incident reason.
    NoKey,     // No key: NoKey, Unverifiable.
    Physical,  // TamperA, TamperB.
    Declared,  // Stolen.
    Unknown,   // Unrestored: the snapshot load lost the real reason.
};

ReasonClass reasonClass(StateReason r);

// Whether a reason may stand in a state. The one table of allowed pairs: the
// snapshot load, the invariants and their tests all ask it. Unrestored is
// allowed in every state.
bool isAllowed(State s, StateReason r);

// A set of reasons: a bit mask, like a [Flags] enum in C#.
class StateReasons {
public:
    constexpr StateReasons() = default;

    static constexpr StateReasons of(StateReason r) {
        StateReasons s;
        s.add(r);
        return s;
    }
    static constexpr StateReasons fromBits(uint32_t bits) {
        StateReasons s;
        s.bits_ = bits;
        return s;
    }

    constexpr bool has(StateReason r) const { return (bits_ & bit(r)) != 0; }
    constexpr void add(StateReason r) { bits_ |= bit(r); }
    constexpr bool empty() const { return bits_ == 0; }
    constexpr uint32_t bits() const { return bits_; }

    // Not empty and every reason is of the "no key" class: condition (b) of
    // spec 5.2, section 4.3 (a short movement may close the incident).
    bool allNoKeyClass() const;

    // Every reason is allowed in this state (table of spec 5.2, section 4.2).
    bool isValidFor(State s) const;

    friend constexpr bool operator==(const StateReasons&, const StateReasons&) = default;

private:
    static constexpr uint32_t bit(StateReason r) { return 1u << static_cast<unsigned>(r); }

    uint32_t bits_ = 0;
};

// Whether the pair (state, movement) is allowed (spec 5.2, section 4.1).
bool isValidPair(State s, Movement m);

// Names for the log and for test output.
const char* stateName(State s);
const char* movementName(Movement m);
const char* powerModeName(PowerMode p);
const char* keyKindName(KeyKind k);
const char* otaOutcomeName(OtaOutcome o);

} // namespace ubisum
