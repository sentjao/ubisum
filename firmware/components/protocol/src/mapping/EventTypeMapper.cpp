#include "protocol/mapping/EventTypeMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_EventType EventTypeMapper::toWire(EventType value)
{
    switch (value) {
        case EventType::BindingComplete:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_BINDING_COMPLETE;
        case EventType::MotionStarted:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOTION_STARTED;
        case EventType::MotionStopped:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOTION_STOPPED;
        case EventType::MovementAllowed:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOVEMENT_ALLOWED;
        case EventType::MovementUnverifiable:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOVEMENT_UNVERIFIABLE;
        case EventType::TamperA:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_TAMPER_A;
        case EventType::TamperB:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_TAMPER_B;
        case EventType::Timer:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_TIMER;
        case EventType::BatteryReserve:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_BATTERY_RESERVE;
        case EventType::BatteryRecovered:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_BATTERY_RECOVERED;
        case EventType::OtaFinished:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_OTA_FINISHED;
        case EventType::CmdStolen:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_STOLEN;
        case EventType::CmdCloseIncident:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_CLOSE_INCIDENT;
        case EventType::CmdSetConfig:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_SET_CONFIG;
        case EventType::CmdOta:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_OTA;
        case EventType::ExternalPowerConnected:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_EXTERNAL_POWER_CONNECTED;
        case EventType::ExternalPowerDisconnected:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_EXTERNAL_POWER_DISCONNECTED;
        case EventType::FaultRecorded:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_FAULT_RECORDED;
        case EventType::CmdCloseStolen:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_CLOSE_STOLEN;
        case EventType::CmdRefused:
            return ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_REFUSED;
    }
    return ubisum_device_protocol_v1_EventType_EVENT_TYPE_UNSPECIFIED;
}

std::optional<EventType> EventTypeMapper::fromWire(ubisum_device_protocol_v1_EventType value)
{
    switch (value) {
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_BINDING_COMPLETE:
            return EventType::BindingComplete;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOTION_STARTED:
            return EventType::MotionStarted;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOTION_STOPPED:
            return EventType::MotionStopped;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOVEMENT_ALLOWED:
            return EventType::MovementAllowed;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_MOVEMENT_UNVERIFIABLE:
            return EventType::MovementUnverifiable;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_TAMPER_A:
            return EventType::TamperA;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_TAMPER_B:
            return EventType::TamperB;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_TIMER:
            return EventType::Timer;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_BATTERY_RESERVE:
            return EventType::BatteryReserve;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_BATTERY_RECOVERED:
            return EventType::BatteryRecovered;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_OTA_FINISHED:
            return EventType::OtaFinished;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_STOLEN:
            return EventType::CmdStolen;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_CLOSE_INCIDENT:
            return EventType::CmdCloseIncident;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_SET_CONFIG:
            return EventType::CmdSetConfig;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_OTA:
            return EventType::CmdOta;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_EXTERNAL_POWER_CONNECTED:
            return EventType::ExternalPowerConnected;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_EXTERNAL_POWER_DISCONNECTED:
            return EventType::ExternalPowerDisconnected;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_FAULT_RECORDED:
            return EventType::FaultRecorded;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_CLOSE_STOLEN:
            return EventType::CmdCloseStolen;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_CMD_REFUSED:
            return EventType::CmdRefused;
        case ubisum_device_protocol_v1_EventType_EVENT_TYPE_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
