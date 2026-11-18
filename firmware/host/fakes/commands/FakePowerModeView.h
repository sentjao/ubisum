#pragma once
#include "core/IPowerModeView.h"
#include "core/Types.h"

namespace ubisum::fakes {

class FakePowerModeView : public IPowerModeView {
public:
    PowerMode mode = PowerMode::Normal;
    PowerMode powerMode() const override { return mode; }
};

} // namespace ubisum::fakes
