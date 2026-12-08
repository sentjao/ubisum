#pragma once
#include "core/Types.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// The machine's state on the wire.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class MachineStateMapper {
public:
    MachineStateMapper() = delete;

    static ubisum_device_protocol_v1_MachineState toWire(State value);
    static std::optional<State> fromWire(ubisum_device_protocol_v1_MachineState value);
};

} // namespace ubisum::mapping
