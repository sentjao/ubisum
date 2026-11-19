#pragma once
#include <cstdint>

namespace ubisum {

// What every service is told when it starts. Built once by the core's start
// and handed to each service in turn; a service keeps what it needs.
struct ServiceStart {
    // The recovery path: a chip reset, or a wake with no usable position in
    // the snapshot. The timer table is empty then, so the owner of a periodic
    // job arms it again; the binding service tells a kept binding again; the
    // modem service cycles the modem's power.
    bool     recover = false;
    // What woke the chip from deep sleep: a mask of WakeReason; 0 when the
    // start was no wake.
    uint32_t wake = 0;
};

} // namespace ubisum
