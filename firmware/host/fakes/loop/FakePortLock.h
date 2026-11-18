#pragma once
#include "core/loop/IPortLock.h"

#include <mutex>

namespace ubisum::fakes {

class FakePortLock : public IPortLock {
public:
    std::mutex m;
    void lock() override { m.lock(); }
    void unlock() override { m.unlock(); }
};

} // namespace ubisum::fakes
