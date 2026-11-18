#pragma once
#include "core/IPowerStatus.h"

namespace ubisum::fakes {

class FakePowerStatus : public IPowerStatus {
public:
    bool canUpdate() const override { return updateAllowed; }
    bool updateAllowed = true;
};

} // namespace ubisum::fakes
