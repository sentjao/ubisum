#pragma once
#include "core/Interface.h"
#include "core/Types.h"

namespace ubisum {

class IOtaEvents : Interface {
public:
    virtual ~IOtaEvents() = default;
    virtual void otaFinished(OtaOutcome outcome) = 0;
};

} // namespace ubisum
