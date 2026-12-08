#include "protocol/commands/ReplyCommands.h"
#include "protocol/commands/CommandValidator.h"
#include <algorithm>
#include <cassert>
#include <string_view>

namespace ubisum::commands {

std::optional<ubisum_device_protocol_v1_ReplyFaultReason> ReplyCommands::load(std::span<const reply::CommandPlace> places,
                                                                               std::span<const uint8_t>            payload)
{
    places_  = {};
    payload_ = payload;
    const auto fault = checkNumbers(places);
    if (!fault)
        places_ = places;
    return fault;
}

uint8_t ReplyCommands::count() const
{
    return static_cast<uint8_t>(places_.size());
}

CmdSeq ReplyCommands::seq(uint8_t index) const
{
    assert(index < places_.size());
    return places_[index].cmdSeq;
}

DecodedCommand ReplyCommands::decode(uint8_t index)
{
    assert(index < places_.size());
    const reply::CommandPlace& place = places_[index];
    if (!decoder_.decode(payload_.subspan(place.offset, place.length)))
        return DecodedCommand::refused(CommandRefusal{NackReason::InvalidCommand, InvalidReason::Undecodable, 0});
    if (const auto refusal = CommandValidator::check(decoder_.command()))
        return DecodedCommand::refused(*refusal);
    return toCore(decoder_.command());
}

// A missing number first: a command without one cannot be compared.
std::optional<ubisum_device_protocol_v1_ReplyFaultReason> ReplyCommands::checkNumbers(std::span<const reply::CommandPlace> places)
{
    for (const reply::CommandPlace& place : places)
    {
        if (!place.hasCmdSeq || place.cmdSeq == 0)
            return ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_CMD_SEQ_MISSING;
    }
    for (size_t i = 1; i < places.size(); ++i)
    {
        if (places[i].cmdSeq <= places[i - 1].cmdSeq)
            return ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_CMD_SEQ_NOT_ASCENDING;
    }
    return std::nullopt;
}

DecodedCommand ReplyCommands::toCore(const ubisum_device_protocol_v1_Command& command)
{
    switch (command.which_body) {
        case ubisum_device_protocol_v1_Command_stolen_tag:
            return DecodedCommand::stolen();
        case ubisum_device_protocol_v1_Command_close_incident_tag:
            return DecodedCommand::closeIncident(command.body.close_incident.incident_id);
        case ubisum_device_protocol_v1_Command_close_stolen_tag:
            return DecodedCommand::closeStolen(command.body.close_stolen.incident_id);
        case ubisum_device_protocol_v1_Command_set_config_tag: {
            const auto& setConfig = command.body.set_config;
            ConfigHash  hash      = {};
            std::copy_n(setConfig.config_hash.bytes, hash.size(), hash.begin());
            return DecodedCommand::setConfig(std::span<const uint8_t>(setConfig.config.bytes, setConfig.config.size), hash);
        }
        case ubisum_device_protocol_v1_Command_ota_tag: {
            constexpr uint64_t kMicrosecondsPerSecond = 1'000'000;
            return DecodedCommand::ota(command.body.ota.time_limit_s * kMicrosecondsPerSecond, std::string_view(command.body.ota.image_path));
        }
        default:
            // The validator lets no other body through.
            return DecodedCommand::refused(CommandRefusal{NackReason::UnknownCommand, InvalidReason::Undecodable, 0});
    }
}

} // namespace ubisum::commands
