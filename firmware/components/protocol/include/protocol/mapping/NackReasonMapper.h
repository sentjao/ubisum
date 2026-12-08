#pragma once
#include "core/ICommandReply.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// Why a command was refused, on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class NackReasonMapper {
public:
    NackReasonMapper() = delete;

    static ubisum_device_protocol_v1_NackReason toWire(NackReason value);
    static std::optional<NackReason> fromWire(ubisum_device_protocol_v1_NackReason value);
};

} // namespace ubisum::mapping
