#pragma once
#include "core/Interface.h"
#include "core/Types.h"

namespace ubisum {

// The number of the last command the machine took (L), read-only. The
// command processor skips a command whose number is not above it: a repeat
// of one already taken. Implemented by the state machine.
class ICommandSeqView : Interface {
public:
    virtual ~ICommandSeqView() = default;
    virtual CmdSeq lastCmdSeq() const = 0;
};

} // namespace ubisum
