#pragma once
#include "core/Interface.h"
#include "core/Types.h"
#include <cstdint>
#include <string_view>

namespace ubisum {

// The update service as the command processor sees it. Implemented by the
// update service.
class IOtaIntake : Interface {
public:
    virtual ~IOtaIntake() = default;

    // OTA's limit and image path under the command's number, before the command
    // reaches the machine; the machine's cell reads the limit by that number
    // (IOta::updateLimitUs). Only keeps them, in a slot of their own: starts
    // nothing and leaves an update in progress as it is -- the machine may
    // answer this command Busy. Copies the path: it is valid only during the
    // call.
    virtual void accept(CmdSeq seq, uint64_t limitUs, std::string_view imagePath) = 0;

    // From the moment the new image is downloaded and verified until the reboot
    // into it or the update's cancel. The outbox drains to empty then, and no
    // new command may be taken: its outcome would keep the drain from ending.
    // The cloud sends the command again to the new image.
    virtual bool isDrainingBeforeReboot() const = 0;
};

} // namespace ubisum
