#include "protocol/mapping/OtaOutcomeMapper.h"

namespace ubisum::mapping {

ubisum_device_protocol_v1_OtaOutcome OtaOutcomeMapper::toWire(OtaOutcome value)
{
    switch (value) {
        case OtaOutcome::Success:
            return ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_SUCCESS;
        case OtaOutcome::Interrupted:
            return ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_INTERRUPTED;
        case OtaOutcome::Error:
            return ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_ERROR;
        case OtaOutcome::ServerRefused:
            return ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_SERVER_REFUSED;
        case OtaOutcome::NoProgress:
            return ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_NO_PROGRESS;
        case OtaOutcome::Timeout:
            return ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_TIMEOUT;
    }
    return ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_UNSPECIFIED;
}

std::optional<OtaOutcome> OtaOutcomeMapper::fromWire(ubisum_device_protocol_v1_OtaOutcome value)
{
    switch (value) {
        case ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_SUCCESS:
            return OtaOutcome::Success;
        case ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_INTERRUPTED:
            return OtaOutcome::Interrupted;
        case ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_ERROR:
            return OtaOutcome::Error;
        case ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_SERVER_REFUSED:
            return OtaOutcome::ServerRefused;
        case ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_NO_PROGRESS:
            return OtaOutcome::NoProgress;
        case ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_TIMEOUT:
            return OtaOutcome::Timeout;
        case ubisum_device_protocol_v1_OtaOutcome_OTA_OUTCOME_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

} // namespace ubisum::mapping
