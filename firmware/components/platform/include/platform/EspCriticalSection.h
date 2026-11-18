#pragma once
#include "core/loop/CriticalSection.h"
#include "freertos/FreeRTOS.h"

namespace ubisum {

// The critical section of the fault record.
class EspCriticalSection : public ICriticalSection {
public:
    void enter() override { portENTER_CRITICAL(&mux_); }
    void exit() override { portEXIT_CRITICAL(&mux_); }

private:
    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
};

} // namespace ubisum
