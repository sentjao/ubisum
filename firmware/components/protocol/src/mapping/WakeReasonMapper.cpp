#include "protocol/mapping/WakeReasonMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_WakeReason WakeReasonMapper::toWire(WakeReason value)
{
    switch (value) {
        case WakeReason::Timer:
            return ubisum_device_protocol_v1_WakeReason_WAKE_REASON_TIMER;
        case WakeReason::Motion:
            return ubisum_device_protocol_v1_WakeReason_WAKE_REASON_MOTION;
        case WakeReason::TamperA:
            return ubisum_device_protocol_v1_WakeReason_WAKE_REASON_TAMPER_A;
        case WakeReason::TamperB:
            return ubisum_device_protocol_v1_WakeReason_WAKE_REASON_TAMPER_B;
        case WakeReason::Pmu:
            return ubisum_device_protocol_v1_WakeReason_WAKE_REASON_PMU;
    }
    return ubisum_device_protocol_v1_WakeReason_WAKE_REASON_UNSPECIFIED;
}

std::optional<WakeReason> WakeReasonMapper::fromWire(ubisum_device_protocol_v1_WakeReason value)
{
    switch (value) {
        case ubisum_device_protocol_v1_WakeReason_WAKE_REASON_TIMER:
            return WakeReason::Timer;
        case ubisum_device_protocol_v1_WakeReason_WAKE_REASON_MOTION:
            return WakeReason::Motion;
        case ubisum_device_protocol_v1_WakeReason_WAKE_REASON_TAMPER_A:
            return WakeReason::TamperA;
        case ubisum_device_protocol_v1_WakeReason_WAKE_REASON_TAMPER_B:
            return WakeReason::TamperB;
        case ubisum_device_protocol_v1_WakeReason_WAKE_REASON_PMU:
            return WakeReason::Pmu;
        case ubisum_device_protocol_v1_WakeReason_WAKE_REASON_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
