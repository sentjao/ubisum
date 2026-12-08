#pragma once
#include "core/Event.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// The machine's events on the wire: the breadcrumb of a fault report.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class EventTypeMapper {
public:
    EventTypeMapper() = delete;

    static ubisum_device_protocol_v1_EventType toWire(EventType value);
    static std::optional<EventType> fromWire(ubisum_device_protocol_v1_EventType value);
};

} // namespace ubisum::mapping
