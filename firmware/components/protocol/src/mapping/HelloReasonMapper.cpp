#include "protocol/mapping/HelloReasonMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_HelloReason HelloReasonMapper::toWire(HelloReason value)
{
    switch (value) {
        case HelloReason::Binding:
            return ubisum_device_protocol_v1_HelloReason_HELLO_REASON_BINDING;
        case HelloReason::Reset:
            return ubisum_device_protocol_v1_HelloReason_HELLO_REASON_RESET;
        case HelloReason::Recovered:
            return ubisum_device_protocol_v1_HelloReason_HELLO_REASON_RECOVERED;
        case HelloReason::SafeMode:
            return ubisum_device_protocol_v1_HelloReason_HELLO_REASON_SAFE_MODE;
    }
    return ubisum_device_protocol_v1_HelloReason_HELLO_REASON_UNSPECIFIED;
}

std::optional<HelloReason> HelloReasonMapper::fromWire(ubisum_device_protocol_v1_HelloReason value)
{
    switch (value) {
        case ubisum_device_protocol_v1_HelloReason_HELLO_REASON_BINDING:
            return HelloReason::Binding;
        case ubisum_device_protocol_v1_HelloReason_HELLO_REASON_RESET:
            return HelloReason::Reset;
        case ubisum_device_protocol_v1_HelloReason_HELLO_REASON_RECOVERED:
            return HelloReason::Recovered;
        case ubisum_device_protocol_v1_HelloReason_HELLO_REASON_SAFE_MODE:
            return HelloReason::SafeMode;
        case ubisum_device_protocol_v1_HelloReason_HELLO_REASON_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
