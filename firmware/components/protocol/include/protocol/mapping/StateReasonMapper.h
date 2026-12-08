#pragma once
#include "core/Types.h"
#include "protocol.pb.h"
#include "pb.h"
#include <optional>
#include <span>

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

    // A set of reasons as the wire's list, in the enum's order; answers the
    // number written. list must hold every reason (checked at build time).
    static pb_size_t toWireList(StateReasons reasons, std::span<ubisum_device_protocol_v1_StateReason, 32> list);
};

} // namespace ubisum::mapping
