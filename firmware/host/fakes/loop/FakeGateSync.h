#pragma once
#include "core/loop/IGateSync.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace ubisum::fakes {

// Single-threaded gate sync: waitOpenSignal returns at once (a "timeout") and
// runs a hook, so a test can play out "wait, time out, re-check, wait again".
class FakeGateSync : public IGateSync {
public:
    int locks = 0, waits = 0, signals = 0, clears = 0;
    std::vector<uint64_t> waitTimeouts;
    std::function<void()> onWait;
    void lock() override { ++locks; }
    void unlock() override {}
    void waitOpenSignal(uint64_t timeoutUs) override {
        ++waits;
        waitTimeouts.push_back(timeoutUs);
        if (onWait) onWait();
    }
    void signalOpen() override { ++signals; }
    void clearOpenSignal() override { ++clears; }
};

} // namespace ubisum::fakes
