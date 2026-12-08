#pragma once
#include "core/loop/TimerTableData.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// An entry of the timer table on the wire: the machine's timers, then the
// services' jobs, in the table's order. The firmware names an entry by its
// index (TimerEntryId); an index outside the table has no wire value.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class TimerEntryMapper {
public:
    TimerEntryMapper() = delete;

    static std::optional<ubisum_device_protocol_v1_TimerEntry> toWire(TimerEntryId id);
    static ubisum_device_protocol_v1_TimerEntry toWire(TimerType value);
    static ubisum_device_protocol_v1_TimerEntry toWire(ServiceTimer value);
    static std::optional<TimerEntryId> fromWire(ubisum_device_protocol_v1_TimerEntry value);
};

} // namespace ubisum::mapping
