#pragma once
#include "core/loop/OperationKind.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// The guarded operations of the services on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class OperationKindMapper {
public:
    OperationKindMapper() = delete;

    static ubisum_device_protocol_v1_OperationKind toWire(OperationKind value);
    static std::optional<OperationKind> fromWire(ubisum_device_protocol_v1_OperationKind value);
};

} // namespace ubisum::mapping
