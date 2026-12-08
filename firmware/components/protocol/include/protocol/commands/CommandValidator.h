#pragma once
#include "core/ICommandReply.h"
#include "protocol.pb.h"
#include <optional>

namespace ubisum::commands {

// Judges a decoded command before the machine sees it: no body is
// UnknownCommand; a field the purpose needs missing is FieldMissing, from the
// v1 required-field table; a value out of its range (an incident number 0, a
// configuration hash not 16 bytes, an image path off the allow-list) is
// FieldOutOfRange. The field is its number in the command's body. What the
// machine judges (an OTA's limit, the configuration's content) is not judged
// here.
class CommandValidator {
public:
    // Nothing when the command may go to the machine.
    static std::optional<CommandRefusal> check(const ubisum_device_protocol_v1_Command& command);
};

} // namespace ubisum::commands
