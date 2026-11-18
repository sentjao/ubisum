#pragma once
#include "core/Interface.h"

namespace ubisum {

class IMotionEvents : Interface {
public:
    virtual ~IMotionEvents() = default;
    virtual void motionStarted() = 0;
    virtual void motionStopped() = 0;
};

} // namespace ubisum
