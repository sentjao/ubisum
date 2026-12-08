#include "protocol/mapping/StateReasonMapper.h"
#include <cstddef>

namespace ubisum::mapping {

ubisum_device_protocol_v1_StateReason StateReasonMapper::toWire(StateReason value)
{
    switch (value) {
        case StateReason::Unbound:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_UNBOUND;
        case StateReason::Bound:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_BOUND;
        case StateReason::Boot:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_BOOT;
        case StateReason::TripEnded:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_TRIP_ENDED;
        case StateReason::ShortMovement:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_SHORT_MOVEMENT;
        case StateReason::ClosedByOwner:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_CLOSED_BY_OWNER;
        case StateReason::OtaFailed:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_OTA_FAILED;
        case StateReason::Charged:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_CHARGED;
        case StateReason::Motion:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_MOTION;
        case StateReason::TripRecheck:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_TRIP_RECHECK;
        case StateReason::Token:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_TOKEN;
        case StateReason::Phone:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_PHONE;
        case StateReason::NoKey:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_NO_KEY;
        case StateReason::Unverifiable:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_UNVERIFIABLE;
        case StateReason::TamperA:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_TAMPER_A;
        case StateReason::TamperB:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_TAMPER_B;
        case StateReason::Stolen:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_STOLEN;
        case StateReason::OtaCommand:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_OTA_COMMAND;
        case StateReason::Unrestored:
            return ubisum_device_protocol_v1_StateReason_STATE_REASON_UNRESTORED;
    }
    return ubisum_device_protocol_v1_StateReason_STATE_REASON_UNSPECIFIED;
}

std::optional<StateReason> StateReasonMapper::fromWire(ubisum_device_protocol_v1_StateReason value)
{
    switch (value) {
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_UNBOUND:
            return StateReason::Unbound;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_BOUND:
            return StateReason::Bound;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_BOOT:
            return StateReason::Boot;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_TRIP_ENDED:
            return StateReason::TripEnded;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_SHORT_MOVEMENT:
            return StateReason::ShortMovement;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_CLOSED_BY_OWNER:
            return StateReason::ClosedByOwner;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_OTA_FAILED:
            return StateReason::OtaFailed;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_CHARGED:
            return StateReason::Charged;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_MOTION:
            return StateReason::Motion;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_TRIP_RECHECK:
            return StateReason::TripRecheck;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_TOKEN:
            return StateReason::Token;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_PHONE:
            return StateReason::Phone;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_NO_KEY:
            return StateReason::NoKey;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_UNVERIFIABLE:
            return StateReason::Unverifiable;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_TAMPER_A:
            return StateReason::TamperA;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_TAMPER_B:
            return StateReason::TamperB;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_STOLEN:
            return StateReason::Stolen;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_OTA_COMMAND:
            return StateReason::OtaCommand;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_UNRESTORED:
            return StateReason::Unrestored;
        case ubisum_device_protocol_v1_StateReason_STATE_REASON_UNSPECIFIED:
        default:
            return std::nullopt;
    }
}

static_assert(kStateReasonCount <= 32, "every reason fits the wire's list");

pb_size_t StateReasonMapper::toWireList(StateReasons reasons, std::span<ubisum_device_protocol_v1_StateReason, 32> list)
{
    pb_size_t count = 0;
    for (size_t index = 0; index < kStateReasonCount; ++index)
    {
        const auto reason = static_cast<StateReason>(index);
        if (!reasons.has(reason))
            continue;
        list[count] = toWire(reason);
        ++count;
    }
    return count;
}

} // namespace ubisum::mapping
