#pragma once
#include "core/Interface.h"
#include "core/Types.h"

namespace ubisum {

// The machine's power mode, read-only. Implemented by the state machine. The
// command processor reads it on the loop task, between two events; a reader on
// another task (the power service) needs the value published atomically.
class IPowerModeView : Interface {
public:
    virtual ~IPowerModeView() = default;
    virtual PowerMode powerMode() const = 0;
};

} // namespace ubisum
