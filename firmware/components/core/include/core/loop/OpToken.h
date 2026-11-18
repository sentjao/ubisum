#pragma once
#include <cstdint>

namespace ubisum {

// The identity of one operation (decision I3). Like a .NET CancellationToken:
// a small value handed to the operation's body. id 0 = no operation.
struct OpToken {
    uint32_t id = 0;
};

} // namespace ubisum
