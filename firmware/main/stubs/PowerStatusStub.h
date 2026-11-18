// Temporary: removed when the power service lands.
#pragma once
#include "core/IPowerStatus.h"
#include "core/loop/IExternalPower.h"

namespace ubisum {

// What the power service will answer, without the PMU: never on external
// power, never charge enough for an update.
class PowerStatusStub : public IPowerStatus, public IExternalPower {
public:
    bool canUpdate() const override { return false; }
    bool externalPower() const override { return false; }
};

} // namespace ubisum
