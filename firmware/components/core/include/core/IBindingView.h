#pragma once
#include "core/Interface.h"

namespace ubisum {

// Whether the device keeps a binding to its owner, read-only. The core asks
// it at the start, before the services start: a missing snapshot on a bound
// device is a lost snapshot, on an unbound one a new device. Implemented by
// the binding service.
class IBindingView : Interface {
public:
    virtual ~IBindingView() = default;
    virtual bool isBound() const = 0;
};

} // namespace ubisum
