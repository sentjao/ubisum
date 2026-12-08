#pragma once
#include "core/Types.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// How a firmware update ended, on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class OtaOutcomeMapper {
public:
    OtaOutcomeMapper() = delete;

    static ubisum_device_protocol_v1_OtaOutcome toWire(OtaOutcome value);
    static std::optional<OtaOutcome> fromWire(ubisum_device_protocol_v1_OtaOutcome value);
};

} // namespace ubisum::mapping
