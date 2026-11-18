#pragma once
#include "core/Interface.h"

namespace ubisum {

// The charge (reserve, recovered) and external power are each one state:
// the latest event replaces an earlier one not yet taken. At every
// measurement the power service compares the charge with the machine's power
// mode: Normal below the reserve threshold puts BatteryReserve, Depleted at or
// above the recovery threshold puts BatteryRecovered, anything else puts
// nothing -- between the two thresholds the mode stays as it is. So a
// replaced or lost event is put right by the next measurement.
class IPowerEvents : Interface {
public:
    virtual ~IPowerEvents() = default;
    virtual void batteryReserve() = 0;
    virtual void batteryRecovered() = 0;
    virtual void externalPowerConnected() = 0;
    virtual void externalPowerDisconnected() = 0;
};

} // namespace ubisum
