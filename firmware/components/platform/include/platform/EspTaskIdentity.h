#pragma once
#include "core/loop/ITaskIdentity.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace ubisum {

class EspTaskIdentity : public ITaskIdentity {
public:
    TaskId current() const override { return reinterpret_cast<TaskId>(xTaskGetCurrentTaskHandle()); }
};

} // namespace ubisum
