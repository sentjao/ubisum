#pragma once
#include "core/Types.h"
#include "core/commands/DecodedCommand.h"

namespace ubisum::fakes {

// One command of a scripted reply.
struct ReplyCommand {
    CmdSeq         seq;
    DecodedCommand command;
};

} // namespace ubisum::fakes
