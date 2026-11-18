#pragma once
#include "core/loop/CriticalSection.h"

#include <mutex>

namespace ubisum::fakes {

// A critical section with real exclusion, for tests where several threads
// record faults (the board's portENTER_CRITICAL is a real lock too).
class HostCriticalSection : public ICriticalSection {
public:
    void enter() override
    {
        m_.lock();
    }
    void exit() override
    {
        m_.unlock();
    }

private:
    std::mutex m_;
};

} // namespace ubisum::fakes
