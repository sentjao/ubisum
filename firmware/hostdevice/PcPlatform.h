#pragma once
// The board's platform seams on a PC (FW-55): what EspClock, EspWakeSignal,
// EspMutex, EspPortLock, EspCriticalSection, EspRandomSource, EspWatchdog,
// EspChipStartReasons and EspLog are on the board. The core and the protocol
// above them are the board's code.
#include "core/IClock.h"
#include "core/ILog.h"
#include "core/ResetReason.h"
#include "core/loop/CriticalSection.h"
#include "core/loop/IGateSync.h"
#include "core/loop/IChipStartReasons.h"
#include "core/loop/ILock.h"
#include "core/loop/IPortLock.h"
#include "core/loop/IRandomSource.h"
#include "core/loop/ITaskIdentity.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/IWatchdog.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <thread>

namespace ubisum::hostdevice {

// The PC's steady clock: keeps running through a process restart, as the
// board's monotonic clock through a reset and a deep sleep.
class SteadyClock : public IClock {
public:
    uint64_t nowMonotonicUs() const override
    {
        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                         std::chrono::steady_clock::now().time_since_epoch())
                                         .count());
    }
};

// A doorbell: a latch and a condition variable, the deadline honoured on the
// steady clock (EspWakeSignal's contract: a ring before the wait is not lost;
// the wait takes it).
class PcWakeSignal : public IWakeSignal {
public:
    explicit PcWakeSignal(const IClock& clock) : clock_(clock) {}

    void ring() override
    {
        {
            std::lock_guard<std::mutex> g(m_);
            rung_ = true;
        }
        cv_.notify_all();
    }

    void waitUntil(std::optional<uint64_t> wakeByUs) override
    {
        std::unique_lock<std::mutex> g(m_);
        if (wakeByUs)
        {
            const uint64_t now = clock_.nowMonotonicUs();
            if (*wakeByUs > now)
                cv_.wait_for(g, std::chrono::microseconds(*wakeByUs - now), [&] { return rung_; });
        }
        else
        {
            cv_.wait(g, [&] { return rung_; });
        }
        rung_ = false;
    }

private:
    const IClock&           clock_;
    std::mutex              m_;
    std::condition_variable cv_;
    bool                    rung_ = false;
};

// The sleep gate's lock and its "opened" signal (EspGateSync's contract).
class PcGateSync : public IGateSync {
public:
    void lock() override { m_.lock(); }
    void unlock() override { m_.unlock(); }
    void waitOpenSignal(uint64_t timeoutUs) override
    {
        std::unique_lock<std::mutex> g(signalLock_);
        cv_.wait_for(g, std::chrono::microseconds(timeoutUs), [&] { return open_; });
    }
    void signalOpen() override
    {
        {
            std::lock_guard<std::mutex> g(signalLock_);
            open_ = true;
        }
        cv_.notify_all();
    }
    void clearOpenSignal() override
    {
        std::lock_guard<std::mutex> g(signalLock_);
        open_ = false;
    }

private:
    std::mutex              m_;
    std::mutex              signalLock_;
    std::condition_variable cv_;
    bool                    open_ = false;
};

// A mutex for a service's lock, a port's lock and the fault record's section.
class PcLock : public ILock, public IPortLock, public ICriticalSection {
public:
    void lock() override { m_.lock(); }
    void unlock() override { m_.unlock(); }
    void enter() override { m_.lock(); }
    void exit() override { m_.unlock(); }

private:
    std::recursive_mutex m_;
};

// A task's identity: the thread's, numbered in the order first seen; the
// thread that builds the core asks first, so it is the loop task, id 1.
class PcTaskIdentity : public ITaskIdentity {
public:
    TaskId current() const override
    {
        std::lock_guard<std::mutex> g(m_);
        const auto [it, added] = ids_.emplace(std::this_thread::get_id(), static_cast<TaskId>(ids_.size() + 1));
        return it->second;
    }

private:
    mutable std::mutex                        m_;
    mutable std::map<std::thread::id, TaskId> ids_;
};

class PcRandomSource : public IRandomSource {
public:
    uint32_t next32() override { return static_cast<uint32_t>(engine_()); }

private:
    std::random_device engine_;
};

// No hang detection on the PC: a hung host device is seen by its test.
class PcWatchdog : public IWatchdog {
public:
    void subscribe() override {}
    void unsubscribe() override {}
    void feed() override {}
};

// The chip's account of this start, given by the host device's life loop.
class PcChipStartReasons : public IChipStartReasons {
public:
    ResetReason      reset       = ResetReason::PowerOn;
    uint32_t         wake        = 0;
    ResetReason      resetReason() const override { return reset; }
    uint32_t         wakeReasons() const override { return wake; }
    bool             imagePendingVerify() const override { return false; }
    ImageFingerprint imageFingerprint() const override { return ImageFingerprint{0x48, 0x4F, 0x53, 0x54}; }   // "HOST"
};

class StderrLog : public ILog {
public:
    std::atomic<bool> muted{false};

    void write(LogLevel level, const char* tag, const char* fmt, va_list args) override
    {
        if (muted.load())
            return;
        static const char* const kLevels[] = {"E", "W", "I", "D"};
        std::lock_guard<std::mutex> g(m_);
        std::fprintf(stderr, "%s %s: ", kLevels[static_cast<int>(level)], tag);
        std::vfprintf(stderr, fmt, args);
        std::fputc('\n', stderr);
    }

private:
    std::mutex m_;
};

} // namespace ubisum::hostdevice
