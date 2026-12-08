#pragma once
#include "core/ICommandReply.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// What was wrong with a command's body, on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class InvalidReasonMapper {
public:
    InvalidReasonMapper() = delete;

    static ubisum_device_protocol_v1_InvalidReason toWire(InvalidReason value);
    static std::optional<InvalidReason> fromWire(ubisum_device_protocol_v1_InvalidReason value);
};

} // namespace ubisum::mapping
