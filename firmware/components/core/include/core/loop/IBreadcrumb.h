#pragma once
#include "core/Event.h"
#include "core/Interface.h"
#include "core/Types.h"

namespace ubisum {

// The breadcrumb the loop writes around each handle() (decision G7).
// FaultRecorder implements it; EventLoop depends on this seam so tests need no
// RTC storage. The axes are passed as their real enums (decision A3): the
// caller hands over EventType/State/Movement/PowerMode and the recorder casts
// to the ints it stores -- no transpose-prone bare integers at the call site.
class IBreadcrumb : Interface {
public:
    virtual ~IBreadcrumb() = default;
    virtual void beginHandling(EventType eventType, State state, Movement movement, PowerMode power) = 0;
    virtual void endHandling() = 0;
};

} // namespace ubisum
