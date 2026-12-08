#pragma once
#include "core/Types.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// Why the machine is depleted, on the wire. The internal None has no wire
// value: it means the field is not set, so the writer gets nothing for it.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class DepletedCauseMapper {
public:
    DepletedCauseMapper() = delete;

    static std::optional<ubisum_device_protocol_v1_DepletedCause> toWire(DepletedCause value);
    static std::optional<DepletedCause> fromWire(ubisum_device_protocol_v1_DepletedCause value);
};

} // namespace ubisum::mapping
