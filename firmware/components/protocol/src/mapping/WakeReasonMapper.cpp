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

pb_size_t WakeReasonMapper::toWireList(uint32_t mask, std::span<ubisum_device_protocol_v1_WakeReason, 32> list)
{
    pb_size_t count = 0;
    for (unsigned bit = 0; bit < 32; ++bit)
    {
        const uint32_t value = 1u << bit;
        if ((mask & value) == 0)
            continue;
        // The writer's switch names every WakeReason; any other bit gives UNSPECIFIED.
        const auto onWire = toWire(static_cast<WakeReason>(value));
        if (onWire == ubisum_device_protocol_v1_WakeReason_WAKE_REASON_UNSPECIFIED)
            continue;
        list[count] = onWire;
        ++count;
    }
    return count;
}

} // namespace ubisum::mapping
