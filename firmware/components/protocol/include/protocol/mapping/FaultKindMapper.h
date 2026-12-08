#pragma once
#include "core/loop/FaultKind.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// The kinds of program faults on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class FaultKindMapper {
public:
    FaultKindMapper() = delete;

    static ubisum_device_protocol_v1_FaultKind toWire(FaultKind value);
    static std::optional<FaultKind> fromWire(ubisum_device_protocol_v1_FaultKind value);
};

} // namespace ubisum::mapping
