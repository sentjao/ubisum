#pragma once
#include "core/Types.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// The machine's power mode on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class PowerModeMapper {
public:
    PowerModeMapper() = delete;

    static ubisum_device_protocol_v1_PowerMode toWire(PowerMode value);
    static std::optional<PowerMode> fromWire(ubisum_device_protocol_v1_PowerMode value);
};

} // namespace ubisum::mapping
