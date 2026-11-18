#pragma once
#include "core/Interface.h"
#include "core/Types.h"
#include "core/commands/DecodedCommand.h"
#include <cstdint>

namespace ubisum {

// The commands of one reply that passed the signature, the frame, the header
// and the binding. Implemented by the reply reader, which keeps the reply in
// its receive buffer until the command processor lets it go; it must not
// change while the command processor holds it. Called on the loop task only;
// every call returns at once.
class IReplyCommands : Interface {
public:
    virtual ~IReplyCommands() = default;

    virtual uint8_t count() const = 0;

    // At least 1 and strictly ascending: the reply reader takes no reply that
    // breaks either.
    virtual CmdSeq seq(uint8_t index) const = 0;

    // Decodes one body, when its turn comes. What it points to stays valid
    // until the next call.
    virtual DecodedCommand decode(uint8_t index) = 0;
};

} // namespace ubisum
