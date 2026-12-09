#include "platform/EspWakeSignal.h"
#include "platform/WaitTicksMapper.h"

namespace ubisum {

static_assert(configTASK_NOTIFICATION_ARRAY_ENTRIES > EspWakeSignal::kNotifyIndex,
              "the doorbell needs CONFIG_FREERTOS_TASK_NOTIFICATION_ARRAY_ENTRIES of 2 or more");

EspWakeSignal::EspWakeSignal(const IClock& clock) : EspWakeSignal(clock, xTaskGetCurrentTaskHandle())
{
}

EspWakeSignal::EspWakeSignal(const IClock& clock, TaskHandle_t task) : clock_(clock), task_(task)
{
}

void EspWakeSignal::ring()
{
    xTaskNotifyGiveIndexed(task_, kNotifyIndex);
}

void EspWakeSignal::waitUntil(std::optional<uint64_t> wakeByUs)
{
    const uint32_t ticks =
        WaitTicksMapper::ticks(clock_.nowMonotonicUs(), wakeByUs, portTICK_PERIOD_MS * 1000u, portMAX_DELAY);
    ulTaskNotifyTakeIndexed(kNotifyIndex, pdTRUE, ticks);
}

} // namespace ubisum
