#include "protocol/commands/CommandDecoder.h"
#include <pb_decode.h>
#include <cstring>

namespace ubisum::commands {

bool CommandDecoder::decode(std::span<const uint8_t> command)
{
    // Cleared whole: the struct's initializer sets only the union's first member.
    std::memset(&command_, 0, sizeof(command_));
    pb_istream_t stream = pb_istream_from_buffer(command.data(), command.size());
    if (pb_decode(&stream, ubisum_device_protocol_v1_Command_fields, &command_))
        return true;
    std::memset(&command_, 0, sizeof(command_));
    return false;
}

} // namespace ubisum::commands
