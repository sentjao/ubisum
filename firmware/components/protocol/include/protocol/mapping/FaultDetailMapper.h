#pragma once
#include "core/loop/FaultKind.h"
#include "protocol.pb.h"
#include <cstdint>

namespace ubisum::mapping {

// A fault row's 16-bit detail as the wire's typed branch, chosen by the row's
// kind. The fault record keeps the detail compact, laid out per kind: an
// internal enum value, an index, an error code or a count. Internal numbers
// never leave the device raw: each goes through its mapper, so the server
// reads names, not this firmware's numbering.
//
// A detail this image does not know (kDetailNotSet, or a value outside its
// enum) gives no branch: the server reads the detail as not set and still
// processes the row. An error code or a count is a value whatever it holds.
class FaultDetailMapper {
public:
    FaultDetailMapper() = delete;

    // Sets row.which_detail and the branch, or leaves which_detail 0.
    static void fill(FaultKind kind, uint16_t detail, ubisum_device_protocol_v1_FaultRow& row);

private:
    static void fillAwakeLimit(uint16_t detail, ubisum_device_protocol_v1_FaultRow& row);
};

} // namespace ubisum::mapping
