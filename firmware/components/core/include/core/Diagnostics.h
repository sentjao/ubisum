#pragma once
#include <cstddef>
#include <cstdint>

namespace ubisum {

// Diagnostic counters of the state machine (HLD section 18.1).
enum class Counter : uint8_t {
    IgnoredEvents,           // Ign cells, including stale timer notices and stale key search results.
    MachineProgramError,     // A bug in the machine: an invalid (state, movement) pair or
                             // a transition into the same state. Must stay 0.
    RepeatedTamper,          // TAMPER of an antenna already in the incident.
    ChecksTotal,             // Entries into Check.
    ChecksByToken,           // Check ended with a token.
    ChecksByPhone,           // Check ended with a phone.
    ChecksNoKey,             // Check ended without a key.
    ShortIncidents,          // Closed as a short movement.
    IncidentsClosedByKey,
    IncidentsClosedByOwner,
    KeySearchStopped,        // Incident key search gave up.
    CommandsInDepleted,      // Commands refused in Depleted.
    PersistFailed,           // ISnapshotStore::persist() failed.
    PlanOverflow,            // Transition plan overflow: a bug.
    // New values go to the end only, and update kCounterCount below.
};

constexpr const char* counterName(Counter c) {
    switch (c) {
        case Counter::IgnoredEvents:          return "IgnoredEvents";
        case Counter::MachineProgramError:    return "MachineProgramError";
        case Counter::RepeatedTamper:         return "RepeatedTamper";
        case Counter::ChecksTotal:            return "ChecksTotal";
        case Counter::ChecksByToken:          return "ChecksByToken";
        case Counter::ChecksByPhone:          return "ChecksByPhone";
        case Counter::ChecksNoKey:            return "ChecksNoKey";
        case Counter::ShortIncidents:         return "ShortIncidents";
        case Counter::IncidentsClosedByKey:   return "IncidentsClosedByKey";
        case Counter::IncidentsClosedByOwner: return "IncidentsClosedByOwner";
        case Counter::KeySearchStopped:       return "KeySearchStopped";
        case Counter::CommandsInDepleted:     return "CommandsInDepleted";
        case Counter::PersistFailed:          return "PersistFailed";
        case Counter::PlanOverflow:           return "PlanOverflow";
    }
    return "?";
}

inline constexpr size_t kCounterCount = static_cast<size_t>(Counter::PlanOverflow) + 1;

// See kStateReasonCount: a forgotten count update fails the build.
static_assert(counterName(static_cast<Counter>(kCounterCount))[0] == '?',
              "kCounterCount is out of date");

} // namespace ubisum
