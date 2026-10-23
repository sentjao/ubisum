#pragma once
#include "core/Interface.h"

namespace ubisum {

// A mutex that may be held across short work but never across a call outward
// (event loop spec 5.6, 8). On the board a static FreeRTOS mutex (priority
// inheritance); on the host a std::mutex. Used for an activity source's
// operation state (IOpLock) and for the timer service's table.
class ILock : Interface {
public:
    virtual ~ILock() = default;
    virtual void lock() = 0;
    virtual void unlock() = 0;
};

// The lock of one ActivitySource (decision I3).
using IOpLock = ILock;

class LockGuard {
public:
    explicit LockGuard(ILock& l) : l_(l) { l_.lock(); }
    ~LockGuard() { l_.unlock(); }
    LockGuard(const LockGuard&) = delete;
    LockGuard& operator=(const LockGuard&) = delete;

private:
    ILock& l_;
};

} // namespace ubisum
