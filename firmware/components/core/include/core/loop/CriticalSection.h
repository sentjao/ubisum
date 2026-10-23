#pragma once
#include "core/Interface.h"

namespace ubisum {

// A short critical section: on the board portENTER_CRITICAL (interrupts off,
// task switching stopped on this core). The body must not wait on anything
// (taking a mutex inside it asserts in FreeRTOS, decision H6). On the host a
// plain mutex stands in. Kept behind an interface so the core has no ESP-IDF
// headers and the host can inject a fake.
class ICriticalSection : Interface {
public:
    virtual ~ICriticalSection() = default;
    virtual void enter() = 0;
    virtual void exit() = 0;
};

// RAII guard for a critical section.
class CriticalGuard {
public:
    explicit CriticalGuard(ICriticalSection& cs) : cs_(cs) { cs_.enter(); }
    ~CriticalGuard() { cs_.exit(); }
    CriticalGuard(const CriticalGuard&) = delete;
    CriticalGuard& operator=(const CriticalGuard&) = delete;

private:
    ICriticalSection& cs_;
};

} // namespace ubisum
