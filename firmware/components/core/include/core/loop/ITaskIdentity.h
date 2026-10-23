#pragma once
#include "core/Interface.h"
#include <cstdint>

namespace ubisum {

// Which task is running right now: on the board xTaskGetCurrentTaskHandle(), on
// the host the thread id. Used to check rules that name a task (spec 5.3, 8):
// the loop task must not enter an operation at the closed gate (L3), and a
// timer may be armed only from the loop task or by its busy owner (I6, L6).
using TaskId = uintptr_t;

class ITaskIdentity : Interface {
public:
    virtual ~ITaskIdentity() = default;
    virtual TaskId current() const = 0;
};

} // namespace ubisum
