#pragma once
#include "core/loop/IGateSync.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace ubisum::fakes {

// The host half of the sleep gate: a mutex, and an "open" signal as a flag +
// condition variable (the board uses a FreeRTOS mutex and an event group).
class HostGateSync : public IGateSync {
public:
    void lock() override { m_.lock(); }
    void unlock() override { m_.unlock(); }
    void waitOpenSignal(uint64_t timeoutUs) override {
        ++waitCount;
        std::unique_lock<std::mutex> g(sm_);
        cv_.wait_for(g, std::chrono::microseconds(timeoutUs), [&] { return open_; });
    }
    void signalOpen() override {
        { std::lock_guard<std::mutex> g(sm_); open_ = true; }
        cv_.notify_all();
    }
    void clearOpenSignal() override {
        std::lock_guard<std::mutex> g(sm_);
        open_ = false;
    }
    std::atomic<int> waitCount{0};
private:
    std::mutex m_;
    std::mutex sm_;
    std::condition_variable cv_;
    bool open_ = false;
};

} // namespace ubisum::fakes
