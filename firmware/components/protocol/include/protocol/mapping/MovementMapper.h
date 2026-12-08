#pragma once
#include "core/Types.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// The machine's movement axis on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class MovementMapper {
public:
    MovementMapper() = delete;

    static ubisum_device_protocol_v1_Movement toWire(Movement value);
    static std::optional<Movement> fromWire(ubisum_device_protocol_v1_Movement value);
};

} // namespace ubisum::mapping
