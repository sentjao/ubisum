#pragma once
// The PC's drivers behind the machine's seams (FW-55 b2): each reads the world
// and puts its events into the loop's port by the call a board driver makes.
// They replace the board's stubs in the host device only.
#include "PcWorld.h"
#include "core/ILog.h"
#include "core/IMotionSensor.h"
#include "core/IMovementAuthorization.h"
#include "core/IPowerStatus.h"
#include "core/ITamperMonitor.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/IExternalPower.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/ports/IKeySearchEvents.h"
#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <thread>

namespace ubisum::hostdevice {

class PcMotionSensor : public IMotionSensor {
public:
    PcMotionSensor(PcWorld& world, ILog& log) : world_(world), log_(log) {}
    void setMode(SensorMode mode, SensorProfile profile) override
    {
        log_.info("sensor", "set %s, %s", sensorModeName(mode), sensorProfileName(profile));
        world_.setSensorMode(mode);
    }

private:
    PcWorld& world_;
    ILog&    log_;
};

class PcTamperMonitor : public ITamperMonitor {
public:
    explicit PcTamperMonitor(PcWorld& world) : world_(world) {}
    void retireBrokenLoops() override { world_.retireBrokenLoops(); }

private:
    PcWorld& world_;
};

class PcPower : public IPowerStatus, public IExternalPower {
public:
    explicit PcPower(PcWorld& world) : world_(world) {}
    bool canUpdate() const override { return world_.canUpdate(); }
    bool externalPower() const override { return world_.externalPower(); }

private:
    PcWorld& world_;
};

// The key search: one KeySearch operation per order, on the service's own
// thread [K-130]. A key in range answers at once, or when it comes; with none
// the search goes on until the machine cancels it at its own limit (NO_KEY).
// "Unverifiable" means the service cannot search: only while the control port
// says the search is broken.
class PcKeySearch : public ActivitySource, public IMovementAuthorization {
public:
    PcKeySearch(const ActivityDeps& deps, IOpLock& lock, IKeySearchEvents& port, PcWorld& world, IWakeSignal& bell)
        : ActivitySource(deps, lock), port_(port), world_(world), bell_(bell)
    {
    }

    void requestCheck(AuthOp op) override
    {
        order_.store(op);
        bell_.ring();
    }

    void cancel(AuthOp op) override
    {
        AuthOp expected = op;
        order_.compare_exchange_strong(expected, 0);
        requestCancel();
    }

    // On the service's thread: the order, if one waits.
    void serve()
    {
        const AuthOp op = order_.exchange(0);
        if (op == 0)
            return;
        runOperation(OperationKind::KeySearch, kLimitUs, [&](OpToken t) { search(t, op); });
    }

protected:
    void onStart(const ServiceStart&) override {}
    void onCancelPendingOrder() override { order_.store(0); }

private:
    // The guard: the machine's keyCheckLimit (30 s) and a margin, as the
    // event loop spec's table of operations gives it (35 s).
    static constexpr uint64_t kLimitUs = 35'000'000;

    void search(OpToken t, AuthOp op)
    {
        for (;;)
        {
            if (cancelRequested(t))
                return;
            if (world_.keySearchBroken())
            {
                port_.movementUnverifiable(op);
                return;
            }
            if (const std::optional<PcKey> key = world_.key())
            {
                port_.movementAllowed(op, key->kind, key->id);
                return;
            }
            world_.waitForKeyChange(std::chrono::milliseconds(100));
        }
    }

    IKeySearchEvents&   port_;
    PcWorld&            world_;
    IWakeSignal&        bell_;
    std::atomic<AuthOp> order_{0};
};

// A service's task: a thread that serves whenever its doorbell rings, until
// the life ends (the session's, K-117; the key search's).
class ServiceThread {
public:
    ServiceThread(std::function<void()> serve, IWakeSignal& bell)
        : bell_(bell), thread_([this, serve = std::move(serve)] {
              while (!stop_.load())
              {
                  serve();
                  bell_.waitUntil(std::nullopt);
              }
          })
    {
    }

    ~ServiceThread()
    {
        stop_.store(true);
        bell_.ring();
        thread_.join();
    }

    ServiceThread(const ServiceThread&) = delete;
    ServiceThread& operator=(const ServiceThread&) = delete;

private:
    IWakeSignal&      bell_;
    std::atomic<bool> stop_{false};
    std::thread       thread_;
};

} // namespace ubisum::hostdevice
