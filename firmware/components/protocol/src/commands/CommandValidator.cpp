#include "protocol/commands/CommandValidator.h"
#include "protocol/commands/ImagePath.h"
#include "protocol/rules/RequiredFieldsV1.h"
#include <string_view>

namespace ubisum::commands {

namespace {

CommandRefusal invalid(InvalidReason reason, uint32_t field)
{
    return CommandRefusal{NackReason::InvalidCommand, reason, field};
}

} // namespace

std::optional<CommandRefusal> CommandValidator::check(const ubisum_device_protocol_v1_Command& command)
{
    if (command.which_body == 0)
        return CommandRefusal{NackReason::UnknownCommand, InvalidReason::Undecodable, 0};

    if (const auto missing = rules::RequiredFieldsV1::firstMissing(ubisum_device_protocol_v1_Command_fields, &command))
        return invalid(InvalidReason::FieldMissing, missing->rule.tags[0]);

    switch (command.which_body) {
        case ubisum_device_protocol_v1_Command_close_incident_tag:
            if (command.body.close_incident.incident_id == 0)
                return invalid(InvalidReason::FieldOutOfRange, ubisum_device_protocol_v1_CloseIncident_incident_id_tag);
            break;
        case ubisum_device_protocol_v1_Command_close_stolen_tag:
            if (command.body.close_stolen.incident_id == 0)
                return invalid(InvalidReason::FieldOutOfRange, ubisum_device_protocol_v1_CloseStolen_incident_id_tag);
            break;
        case ubisum_device_protocol_v1_Command_set_config_tag:
            if (command.body.set_config.config_hash.size != sizeof(command.body.set_config.config_hash.bytes))
                return invalid(InvalidReason::FieldOutOfRange, ubisum_device_protocol_v1_SetConfig_config_hash_tag);
            break;
        case ubisum_device_protocol_v1_Command_ota_tag:
            if (!ImagePath::isValid(std::string_view(command.body.ota.image_path)))
                return invalid(InvalidReason::FieldOutOfRange, ubisum_device_protocol_v1_Ota_image_path_tag);
            break;
        default:
            break;
    }
    return std::nullopt;
}

} // namespace ubisum::commands
