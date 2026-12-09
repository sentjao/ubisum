#include "PcWorld.h"
#include "core/loop/StartFacts.h"

namespace ubisum::hostdevice {

void PcWorld::attach(const PcPorts& ports)
{
    std::lock_guard<std::mutex> g(m_);
    ports_.emplace(ports);
    sleepPlan_.reset();
    if (motionPending_)
    {
        // The sensor's interrupt that woke the chip, read by its driver at the start.
        motionPending_ = false;
        if (moving_)
        {
            ports_->motion.motionStarted();
        }
        else
        {
            ports_->motion.motionStopped();
        }
    }
    for (int i = 0; i < 2; ++i)
    {
        if (!loops_[i].pending)
            continue;
        loops_[i].pending = false;
        if (i == 0)
        {
            ports_->tamper.tamperA();
        }
        else
        {
            ports_->tamper.tamperB();
        }
    }
    if (externalPending_)
    {
        externalPending_ = false;
        if (externalPower_)
        {
            ports_->power.externalPowerConnected();
        }
        else
        {
            ports_->power.externalPowerDisconnected();
        }
    }
    if (batteryPending_)
    {
        batteryPending_ = false;
        if (reserve_)
        {
            ports_->power.batteryReserve();
        }
        else
        {
            ports_->power.batteryRecovered();
        }
    }
}

void PcWorld::detach()
{
    std::lock_guard<std::mutex> g(m_);
    ports_.reset();
}

void PcWorld::fallAsleep(const SleepPlan& plan)
{
    std::lock_guard<std::mutex> g(m_);
    ports_.reset();
    sleepPlan_ = plan;
    wakeReasons_ = 0;
    status_.asleep = true;
    status_.wakeAtUs = plan.wakeAtUs().value_or(0);
}

uint32_t PcWorld::sleepUntilWake()
{
    std::unique_lock<std::mutex> g(m_);
    const auto woken = [&] { return wakeReasons_ != 0; };
    if (const std::optional<uint64_t> wakeAt = sleepPlan_->wakeAtUs())
    {
        const std::chrono::steady_clock::time_point at{std::chrono::microseconds(*wakeAt)};
        if (!cv_.wait_until(g, at, woken))
        {
            wakeReasons_ |= static_cast<uint32_t>(WakeReason::Timer);
        }
    }
    else
    {
        cv_.wait(g, woken);
    }
    const uint32_t result = wakeReasons_;
    wakeReasons_ = 0;
    sleepPlan_.reset();
    status_.asleep = false;
    return result;
}

void PcWorld::wake(uint32_t reason)
{
    if (!sleepPlan_)
        return;
    wakeReasons_ |= reason;
    cv_.notify_all();
}

bool PcWorld::motionMatches() const
{
    return (mode_ == SensorMode::WaitStart && moving_) || (mode_ == SensorMode::WaitStop && !moving_);
}

void PcWorld::setMoving(bool moving)
{
    std::lock_guard<std::mutex> g(m_);
    if (moving_ == moving)
        return;
    moving_ = moving;
    if (!motionMatches())
        return;
    if (ports_)
    {
        if (moving_)
        {
            ports_->motion.motionStarted();
        }
        else
        {
            ports_->motion.motionStopped();
        }
    }
    else if (sleepPlan_ && sleepPlan_->motion())
    {
        motionPending_ = true;
        wake(static_cast<uint32_t>(WakeReason::Motion));
    }
}

void PcWorld::setSensorMode(SensorMode mode)
{
    std::lock_guard<std::mutex> g(m_);
    mode_ = mode;
    // A real sensor set to wait for what is already so interrupts at once.
    if (!ports_ || !motionMatches())
        return;
    if (moving_)
    {
        ports_->motion.motionStarted();
    }
    else
    {
        ports_->motion.motionStopped();
    }
}

void PcWorld::setKey(std::optional<PcKey> key)
{
    {
        std::lock_guard<std::mutex> g(m_);
        key_ = key;
    }
    keyChanged_.notify_all();
}

void PcWorld::setKeySearchBroken(bool broken)
{
    {
        std::lock_guard<std::mutex> g(m_);
        keySearchBroken_ = broken;
    }
    keyChanged_.notify_all();
}

std::optional<PcKey> PcWorld::key() const
{
    std::lock_guard<std::mutex> g(m_);
    return key_;
}

bool PcWorld::keySearchBroken() const
{
    std::lock_guard<std::mutex> g(m_);
    return keySearchBroken_;
}

void PcWorld::waitForKeyChange(std::chrono::milliseconds bound)
{
    std::unique_lock<std::mutex> g(m_);
    keyChanged_.wait_for(g, bound);
}

void PcWorld::setLoop(Antenna antenna, bool cut)
{
    std::lock_guard<std::mutex> g(m_);
    Loop& loop = loops_[antenna == Antenna::A ? 0 : 1];
    if (!cut)
    {
        loop = Loop{};   // Whole again: back in service.
        return;
    }
    if (loop.cut)
        return;
    loop.cut = true;
    if (loop.retired)
        return;
    if (!ports_)
    {
        // No tamper wake is armed in F1: the next life reports it.
        loop.pending = true;
        return;
    }
    if (antenna == Antenna::A)
    {
        ports_->tamper.tamperA();
    }
    else
    {
        ports_->tamper.tamperB();
    }
}

void PcWorld::retireBrokenLoops()
{
    std::lock_guard<std::mutex> g(m_);
    for (Loop& loop : loops_)
    {
        if (loop.cut)
        {
            loop.retired = true;
            loop.pending = false;
        }
    }
}

void PcWorld::setBatteryReserve(bool reserve)
{
    std::lock_guard<std::mutex> g(m_);
    reserve_ = reserve;
    if (!ports_)
    {
        batteryPending_ = true;
        return;
    }
    if (reserve_)
    {
        ports_->power.batteryReserve();
    }
    else
    {
        ports_->power.batteryRecovered();
    }
}

void PcWorld::setExternalPower(bool on)
{
    std::lock_guard<std::mutex> g(m_);
    if (externalPower_ == on)
        return;
    externalPower_ = on;
    if (!ports_)
    {
        externalPending_ = true;
        if (sleepPlan_ && sleepPlan_->pmu())
        {
            wake(static_cast<uint32_t>(WakeReason::Pmu));
        }
        return;
    }
    if (on)
    {
        ports_->power.externalPowerConnected();
    }
    else
    {
        ports_->power.externalPowerDisconnected();
    }
}

bool PcWorld::externalPower() const
{
    std::lock_guard<std::mutex> g(m_);
    return externalPower_;
}

bool PcWorld::canUpdate() const
{
    std::lock_guard<std::mutex> g(m_);
    return externalPower_ || !reserve_;
}

PcStatus PcWorld::status() const
{
    std::lock_guard<std::mutex> g(m_);
    return status_;
}

} // namespace ubisum::hostdevice
