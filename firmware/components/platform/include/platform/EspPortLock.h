#pragma once
#include "core/loop/IPortLock.h"
#include "freertos/FreeRTOS.h"

namespace ubisum {

// The lock of one port buffer: a critical section. Held for a fraction of a
// microsecond; nothing inside may wait.
class EspPortLock : public IPortLock {
public:
    void lock() override { portENTER_CRITICAL(&mux_); }
    void unlock() override { portEXIT_CRITICAL(&mux_); }

private:
    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
};

} // namespace ubisum
