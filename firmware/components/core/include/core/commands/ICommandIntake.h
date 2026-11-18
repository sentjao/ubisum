#pragma once
#include "core/Interface.h"
#include "core/commands/IReplyCommands.h"

namespace ubisum {

// The command processor as the reply's reader sees it: whether it is free,
// and how a reply's commands are handed to it. Called on the loop task only;
// every call returns at once.
class ICommandIntake : Interface {
public:
    virtual ~ICommandIntake() = default;

    // No reply held: the receive buffer may be read and reused.
    virtual bool isIdle() const = 0;

    // Takes the commands of a sound reply and checks nothing yet. Only an idle
    // processor takes one; over an unfinished reply it is a contract violation.
    // Borrows the reply: the object, the receive buffer behind it and the
    // commands' numbers stay unchanged until isIdle() is true again.
    virtual void begin(IReplyCommands& commands) = 0;
};

} // namespace ubisum
