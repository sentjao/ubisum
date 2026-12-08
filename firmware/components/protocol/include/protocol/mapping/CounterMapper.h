#pragma once
#include "core/Diagnostics.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// The diagnostic counters on the wire, matched by name.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class CounterMapper {
public:
    CounterMapper() = delete;

    static ubisum_device_protocol_v1_DiagnosticCounter toWire(Counter value);
    static std::optional<Counter> fromWire(ubisum_device_protocol_v1_DiagnosticCounter value);
};

} // namespace ubisum::mapping
