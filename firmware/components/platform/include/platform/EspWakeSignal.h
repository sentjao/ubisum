#pragma once
#include "core/IClock.h"
#include "core/loop/IWakeSignal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace ubisum {

// The loop's doorbell: a notification of the loop task at index 1 (index 0
// belongs to ESP-IDF's own components). Built on the loop task: that task is
// the one rung, and it is known before anything can ring.
class EspWakeSignal : public IWakeSignal {
public:
    static constexpr UBaseType_t kNotifyIndex = 1;

    explicit EspWakeSignal(const IClock& clock);

    void ring() override;
    void waitUntil(std::optional<uint64_t> wakeByUs) override;

private:
    const IClock& clock_;
    TaskHandle_t  loopTask_;
};

} // namespace ubisum
