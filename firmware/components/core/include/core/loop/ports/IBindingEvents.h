#pragma once
#include "core/Interface.h"

namespace ubisum {

class IBindingEvents : Interface {
public:
    virtual ~IBindingEvents() = default;
    virtual void bindingComplete() = 0;
};

} // namespace ubisum
