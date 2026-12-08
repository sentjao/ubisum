#pragma once
#include "core/loop/FaultKind.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// Which contract between components was broken, on the wire. The firmware
// calls it ContractViolationKind; the wire keeps the name ContractId.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class ContractIdMapper {
public:
    ContractIdMapper() = delete;

    static ubisum_device_protocol_v1_ContractId toWire(ContractViolationKind value);
    static std::optional<ContractViolationKind> fromWire(ubisum_device_protocol_v1_ContractId value);
};

} // namespace ubisum::mapping
