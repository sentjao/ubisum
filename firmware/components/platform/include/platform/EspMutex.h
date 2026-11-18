#pragma once
#include "core/loop/ILock.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <cstdint>

namespace ubisum {

// A mutex with priority inheritance, in static memory. Every wait has an end:
// a lock not given back within kLockWaitMs is a deadlock, an error in our
// code, and ends in a panic -- the crash guard counts it.
class EspMutex : public ILock {
public:
    static constexpr uint32_t kLockWaitMs = 10'000;

    explicit EspMutex(const char* name);
    EspMutex(const EspMutex&) = delete;
    EspMutex& operator=(const EspMutex&) = delete;

    void lock() override;
    void unlock() override;

private:
    const char*       name_;
    StaticSemaphore_t storage_;
    SemaphoreHandle_t handle_;
};

} // namespace ubisum
