#pragma once
#include "core/Event.h"
#include <cstddef>
#include <cstdint>

namespace ubisum {

// The row of the cell table (table document, draft 3, section 3): every
// EventType except Timer, then one row per TimerType, in the order of the
// two enumerations. keyOf() is the only place where a Timer is split by its
// type.
enum class EventKey : uint8_t {
    BindingComplete,
    MotionStarted,
    MotionStopped,
    MovementAllowed,
    MovementUnverifiable,
    TamperA,
    TamperB,
    BatteryReserve,
    BatteryRecovered,
    OtaFinished,
    CmdStolen,
    CmdCloseIncident,
    CmdSetConfig,
    CmdOta,
    ExternalPowerConnected,
    ExternalPowerDisconnected,
    FaultRecorded,
    CmdCloseStolen,
    CmdRefused,
    TimerCheckLimit,
    TimerTripRecheck,
    TimerAutosleep,
    TimerParkingFix,
    TimerHeartbeat,
    TimerGnss,
    TimerIncidentTx,
    TimerStill,
    TimerMovementConfirm,
    TimerOtaTimeout,
    TimerFaultReport,
    Count,  // The number of rows; never a real key.
};

inline constexpr std::size_t kEventKeyCount = static_cast<std::size_t>(EventKey::Count);

// One row per event type except Timer, one per timer type. A new EventType or
// TimerType breaks the exhaustive switches in keyOf() first, and the table
// check right after: no event can slip past the table.
static_assert(kEventKeyCount == kEventTypeCount - 1 + kTimerTypeCount,
              "EventKey must have one row per EventType (but Timer) and per TimerType");

EventKey keyOf(const Event& e);

} // namespace ubisum
