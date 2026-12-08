#pragma once
#include "core/loop/StartFacts.h"
#include "protocol.pb.h"
#include "pb.h"
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::mapping {

// One wake source on the wire. The start's wake mask is a set of these; the batch writer lists its bits.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class WakeReasonMapper {
public:
    WakeReasonMapper() = delete;

    static ubisum_device_protocol_v1_WakeReason toWire(WakeReason value);
    static std::optional<WakeReason> fromWire(ubisum_device_protocol_v1_WakeReason value);

    // The start's wake mask as the wire's list, lowest bit first; a bit that
    // names no WakeReason is left out. Answers the number written.
    static pb_size_t toWireList(uint32_t mask, std::span<ubisum_device_protocol_v1_WakeReason, 32> list);
};

} // namespace ubisum::mapping
