#pragma once
#include "core/loop/CriticalSection.h"
#include "core/loop/ILock.h"
#include "core/loop/IPortLock.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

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

// The critical section of the fault record.
class EspCriticalSection : public ICriticalSection {
public:
    void enter() override { portENTER_CRITICAL(&mux_); }
    void exit() override { portEXIT_CRITICAL(&mux_); }

private:
    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
};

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
