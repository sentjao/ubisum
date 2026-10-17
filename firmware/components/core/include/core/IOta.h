#pragma once
#include "core/Interface.h"
#include "core/Types.h"
#include <cstdint>

namespace ubisum {

// Firmware update service (HLD section 17). The body of the OTA command stays
// with the command processor; the service takes it by its number.
class IOta : Interface {
public:
    virtual ~IOta() = default;

    // Update limit from the accepted OTA command.
    virtual uint64_t updateLimitUs(CmdSeq seq) const = 0;

    // Starts downloading the image of this command; ends with OtaFinished.
    virtual void startUpdate(CmdSeq seq) = 0;

    // The old firmware is intact in the other partition.
    virtual void abortUpdate() = 0;

    virtual void reboot() = 0;
};

} // namespace ubisum
