#pragma once
#include "core/loop/FaultKind.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// Which of its own invariants the machine broke, on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class StateMachineErrorKindMapper {
public:
    StateMachineErrorKindMapper() = delete;

    static ubisum_device_protocol_v1_StateMachineErrorKind toWire(StateMachineErrorKind value);
    static std::optional<StateMachineErrorKind> fromWire(ubisum_device_protocol_v1_StateMachineErrorKind value);
};

} // namespace ubisum::mapping
