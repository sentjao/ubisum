#pragma once
#include "core/Interface.h"
#include "core/Types.h"
#include <cstdint>

namespace ubisum {

// Firmware update service. The OTA command's limit and image
// path reach the service before the command reaches the machine (IOtaIntake);
// the machine names them by the command's number.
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
