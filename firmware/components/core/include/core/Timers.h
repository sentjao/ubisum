#pragma once
#include <cstddef>
#include <cstdint>

namespace ubisum {

// Which timer (spec 5.2, section 6). A timer has no arming number: whether a
// notice is current is decided by the timer table (IMachineTimers::consume,
// decisions F3, G14, H2).
enum class TimerType : uint8_t {
    CheckLimit,       // Limit of one key search.
    TripRecheck,      // Key check while riding without stops.
    Autosleep,        // Trip parked long enough: back to Guard.
    ParkingFix,       // Parking position some minutes after a trip.
    Heartbeat,        // Periodic telemetry.
    Gnss,             // Next track point of an incident.
    IncidentTx,       // Next transmission of an incident.
    Still,            // Incident stopped for a minute.
    MovementConfirm,  // Incident movement became long enough.
    OtaTimeout,       // Limit of a firmware update.
    FaultReport,      // A fault report is due (spec change Ch3 10.3).
    // New values go to the end only, and update kTimerTypeCount below.
};

constexpr const char* timerName(TimerType t) {
    switch (t) {
        case TimerType::CheckLimit:      return "CheckLimit";
        case TimerType::TripRecheck:     return "TripRecheck";
        case TimerType::Autosleep:       return "Autosleep";
        case TimerType::ParkingFix:      return "ParkingFix";
        case TimerType::Heartbeat:       return "Heartbeat";
        case TimerType::Gnss:            return "Gnss";
        case TimerType::IncidentTx:      return "IncidentTx";
        case TimerType::Still:           return "Still";
        case TimerType::MovementConfirm: return "MovementConfirm";
        case TimerType::OtaTimeout:      return "OtaTimeout";
        case TimerType::FaultReport:     return "FaultReport";
    }
    return "?";
}

inline constexpr size_t kTimerTypeCount = static_cast<size_t>(TimerType::FaultReport) + 1;

// See kStateReasonCount: a forgotten count update fails the build.
static_assert(timerName(static_cast<TimerType>(kTimerTypeCount))[0] == '?',
              "kTimerTypeCount is out of date");

constexpr size_t timerIndex(TimerType t) { return static_cast<size_t>(t); }

} // namespace ubisum
