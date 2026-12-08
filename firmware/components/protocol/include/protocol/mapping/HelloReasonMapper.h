#pragma once
#include "core/Outbox.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// Why a HELLO was sent, on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class HelloReasonMapper {
public:
    HelloReasonMapper() = delete;

    static ubisum_device_protocol_v1_HelloReason toWire(HelloReason value);
    static std::optional<HelloReason> fromWire(ubisum_device_protocol_v1_HelloReason value);
};

} // namespace ubisum::mapping
