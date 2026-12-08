#pragma once
#include "core/Types.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// The reasons of the machine's states on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class StateReasonMapper {
public:
    StateReasonMapper() = delete;

    static ubisum_device_protocol_v1_StateReason toWire(StateReason value);
    static std::optional<StateReason> fromWire(ubisum_device_protocol_v1_StateReason value);
};

} // namespace ubisum::mapping
