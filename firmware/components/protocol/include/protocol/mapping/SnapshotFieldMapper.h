#pragma once
#include "core/loop/FaultKind.h"
#include "protocol.pb.h"
#include <cstdint>
#include <optional>

namespace ubisum::mapping {

// One field of the machine snapshot on the wire: a bit of the SnapshotPartial
// detail.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class SnapshotFieldMapper {
public:
    SnapshotFieldMapper() = delete;

    static ubisum_device_protocol_v1_SnapshotField toWire(SnapshotField value);
    static std::optional<SnapshotField> fromWire(ubisum_device_protocol_v1_SnapshotField value);

    // The SnapshotPartial detail's mask as the wire's list, in the enum's
    // order; bits this image does not know are skipped. Answers whether the
    // list holds anything: an empty list is never sent.
    static bool toWireList(uint16_t mask, ubisum_device_protocol_v1_SnapshotFields& fields);
};

} // namespace ubisum::mapping
