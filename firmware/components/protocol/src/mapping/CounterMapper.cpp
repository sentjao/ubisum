#include "protocol/mapping/CounterMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_DiagnosticCounter CounterMapper::toWire(Counter value)
{
    switch (value) {
        case Counter::IgnoredEvents:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_IGNORED_EVENTS;
        case Counter::RepeatedTamper:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_REPEATED_TAMPER;
        case Counter::ChecksTotal:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_TOTAL;
        case Counter::ChecksByToken:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_BY_TOKEN;
        case Counter::ChecksByPhone:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_BY_PHONE;
        case Counter::ChecksNoKey:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_NO_KEY;
        case Counter::ShortIncidents:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_SHORT_INCIDENTS;
        case Counter::IncidentsClosedByKey:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_INCIDENTS_CLOSED_BY_KEY;
        case Counter::IncidentsClosedByOwner:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_INCIDENTS_CLOSED_BY_OWNER;
        case Counter::KeySearchStopped:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_KEY_SEARCH_STOPPED;
        case Counter::CommandsInDepleted:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_COMMANDS_IN_DEPLETED;
        case Counter::PersistFailed:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_PERSIST_FAILED;
        case Counter::PlanOverflow:
            return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_PLAN_OVERFLOW;
    }
    return ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_UNSPECIFIED;
}

std::optional<Counter> CounterMapper::fromWire(ubisum_device_protocol_v1_DiagnosticCounter value)
{
    switch (value) {
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_IGNORED_EVENTS:
            return Counter::IgnoredEvents;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_REPEATED_TAMPER:
            return Counter::RepeatedTamper;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_TOTAL:
            return Counter::ChecksTotal;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_BY_TOKEN:
            return Counter::ChecksByToken;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_BY_PHONE:
            return Counter::ChecksByPhone;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_CHECKS_NO_KEY:
            return Counter::ChecksNoKey;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_SHORT_INCIDENTS:
            return Counter::ShortIncidents;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_INCIDENTS_CLOSED_BY_KEY:
            return Counter::IncidentsClosedByKey;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_INCIDENTS_CLOSED_BY_OWNER:
            return Counter::IncidentsClosedByOwner;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_KEY_SEARCH_STOPPED:
            return Counter::KeySearchStopped;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_COMMANDS_IN_DEPLETED:
            return Counter::CommandsInDepleted;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_PERSIST_FAILED:
            return Counter::PersistFailed;
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_PLAN_OVERFLOW:
            return Counter::PlanOverflow;
        // Deprecated: the machine's program errors are fault rows.
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_MACHINE_PROGRAM_ERROR:
        case ubisum_device_protocol_v1_DiagnosticCounter_DIAGNOSTIC_COUNTER_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
