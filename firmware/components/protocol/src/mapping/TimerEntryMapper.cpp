#include "protocol/mapping/TimerEntryMapper.h"

namespace ubisum::mapping {

std::optional<ubisum_device_protocol_v1_TimerEntry> TimerEntryMapper::toWire(TimerEntryId id)
{
    if (isMachineEntry(id))
        return toWire(static_cast<TimerType>(id));
    if (id >= kTimerEntryCount)
        return std::nullopt;
    return toWire(static_cast<ServiceTimer>(id - kTimerTypeCount));
}

ubisum_device_protocol_v1_TimerEntry TimerEntryMapper::toWire(TimerType value)
{
    switch (value) {
        case TimerType::CheckLimit:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_CHECK_LIMIT;
        case TimerType::TripRecheck:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_TRIP_RECHECK;
        case TimerType::Autosleep:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_AUTOSLEEP;
        case TimerType::ParkingFix:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_PARKING_FIX;
        case TimerType::Heartbeat:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_HEARTBEAT;
        case TimerType::Gnss:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_GNSS;
        case TimerType::IncidentTx:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_INCIDENT_TX;
        case TimerType::Still:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_STILL;
        case TimerType::MovementConfirm:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_MOVEMENT_CONFIRM;
        case TimerType::OtaTimeout:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_OTA_TIMEOUT;
        case TimerType::FaultReport:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_FAULT_REPORT;
    }
    return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_UNSPECIFIED;
}

ubisum_device_protocol_v1_TimerEntry TimerEntryMapper::toWire(ServiceTimer value)
{
    switch (value) {
        case ServiceTimer::BatteryCheck:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_BATTERY_CHECK;
        case ServiceTimer::SessionRetry:
            return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_SESSION_RETRY;
    }
    return ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_UNSPECIFIED;
}

std::optional<TimerEntryId> TimerEntryMapper::fromWire(ubisum_device_protocol_v1_TimerEntry value)
{
    switch (value) {
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_CHECK_LIMIT:
            return entryId(TimerType::CheckLimit);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_TRIP_RECHECK:
            return entryId(TimerType::TripRecheck);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_AUTOSLEEP:
            return entryId(TimerType::Autosleep);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_PARKING_FIX:
            return entryId(TimerType::ParkingFix);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_HEARTBEAT:
            return entryId(TimerType::Heartbeat);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_GNSS:
            return entryId(TimerType::Gnss);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_INCIDENT_TX:
            return entryId(TimerType::IncidentTx);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_STILL:
            return entryId(TimerType::Still);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_MOVEMENT_CONFIRM:
            return entryId(TimerType::MovementConfirm);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_OTA_TIMEOUT:
            return entryId(TimerType::OtaTimeout);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_FAULT_REPORT:
            return entryId(TimerType::FaultReport);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_BATTERY_CHECK:
            return entryId(ServiceTimer::BatteryCheck);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_SESSION_RETRY:
            return entryId(ServiceTimer::SessionRetry);
        case ubisum_device_protocol_v1_TimerEntry_TIMER_ENTRY_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
