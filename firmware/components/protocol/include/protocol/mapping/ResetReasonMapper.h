#pragma once
#include "core/ResetReason.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// Why the chip started, on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class ResetReasonMapper {
public:
    ResetReasonMapper() = delete;

    static ubisum_device_protocol_v1_ResetReason toWire(ResetReason value);
    static std::optional<ResetReason> fromWire(ubisum_device_protocol_v1_ResetReason value);
};

} // namespace ubisum::mapping
