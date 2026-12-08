#pragma once
#include "core/Types.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// The modem's antenna on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class AntennaMapper {
public:
    AntennaMapper() = delete;

    static ubisum_device_protocol_v1_Antenna toWire(Antenna value);
    static std::optional<Antenna> fromWire(ubisum_device_protocol_v1_Antenna value);
};

} // namespace ubisum::mapping
