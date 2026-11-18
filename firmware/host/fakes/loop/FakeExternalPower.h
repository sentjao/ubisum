#pragma once
#include "core/loop/IExternalPower.h"

#include <functional>

namespace ubisum::fakes {

class FakeExternalPower : public IExternalPower {
public:
    bool external = false;
    std::function<void()> onRead;   // runs before each read (e.g. unplug "between" reads)
    bool externalPower() const override {
        if (onRead) onRead();
        return external;
    }
};

} // namespace ubisum::fakes
