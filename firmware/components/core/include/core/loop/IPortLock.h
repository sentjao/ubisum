#pragma once
#include "core/Interface.h"

namespace ubisum {

// The short lock of one port's buffer (event loop spec 9.2, decision J15).
//
// On the board it is an ESP-IDF critical section (portENTER_CRITICAL /
// portEXIT_CRITICAL over a portMUX_TYPE): interrupts off on this core and a
// spinlock against the other core. Not a mutex: the lock is held for a fraction
// of a microsecond, it is taken many times per pass, and a critical section can
// be used from an ISR (a future ...FromIsr method).
//
// Rules of a critical section: very short; nothing inside that can wait; no
// blocking FreeRTOS call (that asserts -> panic, decision H6). Under the port
// lock only the port's own fields -- never record(), ring() or handle().
//
// On the host a std::mutex stands in, so ThreadSanitizer sees every access.
class IPortLock : Interface {
public:
    virtual ~IPortLock() = default;
    virtual void lock() = 0;
    virtual void unlock() = 0;
};

class PortGuard {
public:
    explicit PortGuard(IPortLock& l) : l_(l) { l_.lock(); }
    ~PortGuard() { l_.unlock(); }
    PortGuard(const PortGuard&) = delete;
    PortGuard& operator=(const PortGuard&) = delete;

private:
    IPortLock& l_;
};

} // namespace ubisum
