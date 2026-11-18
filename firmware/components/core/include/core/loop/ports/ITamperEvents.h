#pragma once
#include "core/Interface.h"

namespace ubisum {

class ITamperEvents : Interface {
public:
    virtual ~ITamperEvents() = default;
    virtual void tamperA() = 0;
    virtual void tamperB() = 0;
};

} // namespace ubisum
