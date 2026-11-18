#pragma once
#include "core/loop/IGateSync.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "platform/EspMutex.h"

namespace ubisum {

// The platform half of the sleep gate: a mutex, and an event group whose one
// bit says "open". Waiters wait for the bit; a task's own notification is left
// to the task.
class EspGateSync : public IGateSync {
public:
    EspGateSync();
    EspGateSync(const EspGateSync&) = delete;
    EspGateSync& operator=(const EspGateSync&) = delete;

    void lock() override { mutex_.lock(); }
    void unlock() override { mutex_.unlock(); }
    void waitOpenSignal(uint64_t timeoutUs) override;
    void signalOpen() override;
    void clearOpenSignal() override;

private:
    static constexpr EventBits_t kOpen = 1u << 0;

    EspMutex           mutex_{"sleep gate"};
    StaticEventGroup_t storage_;
    EventGroupHandle_t group_;
};

} // namespace ubisum
