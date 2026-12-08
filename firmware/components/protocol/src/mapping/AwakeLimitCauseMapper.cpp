#include "protocol/mapping/AwakeLimitCauseMapper.h"

namespace ubisum::mapping {

std::optional<ubisum_device_protocol_v1_AwakeLimitCause> AwakeLimitCauseMapper::toWire(ForcedCause value)
{
    switch (value) {
        case ForcedCause::IdleLimit:
            return ubisum_device_protocol_v1_AwakeLimitCause_AWAKE_LIMIT_CAUSE_IDLE;
        case ForcedCause::AwakeInPositionLimit:
            return ubisum_device_protocol_v1_AwakeLimitCause_AWAKE_LIMIT_CAUSE_AWAKE_IN_POSITION;
        case ForcedCause::StateDurationLimit:
            return ubisum_device_protocol_v1_AwakeLimitCause_AWAKE_LIMIT_CAUSE_STATE_DURATION;
        case ForcedCause::None:
        case ForcedCause::OperationStuck:
            return std::nullopt;
    }
    return std::nullopt;
}

std::optional<ForcedCause> AwakeLimitCauseMapper::fromWire(ubisum_device_protocol_v1_AwakeLimitCause value)
{
    switch (value) {
        case ubisum_device_protocol_v1_AwakeLimitCause_AWAKE_LIMIT_CAUSE_IDLE:
            return ForcedCause::IdleLimit;
        case ubisum_device_protocol_v1_AwakeLimitCause_AWAKE_LIMIT_CAUSE_AWAKE_IN_POSITION:
            return ForcedCause::AwakeInPositionLimit;
        case ubisum_device_protocol_v1_AwakeLimitCause_AWAKE_LIMIT_CAUSE_STATE_DURATION:
            return ForcedCause::StateDurationLimit;
        case ubisum_device_protocol_v1_AwakeLimitCause_AWAKE_LIMIT_CAUSE_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
