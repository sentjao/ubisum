#pragma once
#include "core/Config.h"
#include "core/Interface.h"
#include "core/Types.h"

namespace ubisum {

// Settings in NVS.
class IConfigStore : Interface {
public:
    virtual ~IConfigStore() = default;

    virtual const MachineConfig& machine() const = 0;

    // Applies SET_CONFIG on trial: schema and the order of the Check
    // timeouts. false: rejected, the old settings stay. Rolled back if the
    // next session does not happen. A repeat is harmless.
    virtual bool applyTrial(CmdSeq seq) = 0;
};

} // namespace ubisum
