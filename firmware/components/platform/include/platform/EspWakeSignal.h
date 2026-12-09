#pragma once
#include "core/IClock.h"
#include "core/loop/IWakeSignal.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace ubisum {

// A task's doorbell: a notification of the task at index 1 (index 0 belongs
// to ESP-IDF's own components). The loop's is built on the loop task: that
// task is the one rung, and it is known before anything can ring. Another
// service's task is named by its handle; only that task waits on it.
class EspWakeSignal : public IWakeSignal {
public:
    static constexpr UBaseType_t kNotifyIndex = 1;

    explicit EspWakeSignal(const IClock& clock);
    EspWakeSignal(const IClock& clock, TaskHandle_t task);

    void ring() override;
    void waitUntil(std::optional<uint64_t> wakeByUs) override;

private:
    const IClock& clock_;
    TaskHandle_t  task_;
};

} // namespace ubisum
