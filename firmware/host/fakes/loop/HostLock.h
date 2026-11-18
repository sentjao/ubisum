#pragma once
#include "core/loop/ILock.h"

#include <atomic>
#include <mutex>

namespace ubisum::fakes {

// A real mutex that also says whether it is held (for the J9 check).
class HostLock : public ILock {
public:
    std::mutex m;
    std::atomic<bool> held{false};
    void lock() override { m.lock(); held = true; }
    void unlock() override { held = false; m.unlock(); }
};

} // namespace ubisum::fakes
