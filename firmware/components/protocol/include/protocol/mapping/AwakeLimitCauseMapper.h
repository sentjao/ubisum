#pragma once
#include "core/loop/SleepPlan.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::mapping {

// Why an awake limit tripped, on the wire: the forced-sleep causes that are an
// awake limit. None and OperationStuck are not, so they have no wire value.
// Both directions are full switches: a new internal value without its wire
// pair does not compile; a wire number this firmware does not know is read as
// unknown (nullopt), and the caller applies the field's rule.
class AwakeLimitCauseMapper {
public:
    AwakeLimitCauseMapper() = delete;

    static std::optional<ubisum_device_protocol_v1_AwakeLimitCause> toWire(ForcedCause value);
    static std::optional<ForcedCause> fromWire(ubisum_device_protocol_v1_AwakeLimitCause value);
};

} // namespace ubisum::mapping
