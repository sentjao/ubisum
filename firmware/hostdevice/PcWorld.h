#pragma once
// What the board's sensors would measure, for the host device (FW-55 b2): the
// bike moving or not, a key in range, the antenna loops, the battery level,
// external power. It outlives the lives; the control port changes it, the PC
// sensors read it and put their events into the loop's ports by the calls a
// board driver makes. While the device sleeps, a change of an armed wake
// source wakes it.
#include "core/IMotionSensor.h"
#include "core/Types.h"
#include "core/loop/SleepPlan.h"
#include "core/loop/ports/IKeySearchEvents.h"
#include "core/loop/ports/IMotionEvents.h"
#include "core/loop/ports/IPowerEvents.h"
#include "core/loop/ports/ITamperEvents.h"
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

namespace ubisum::hostdevice {

struct PcKey {
    KeyKind kind = KeyKind::Token;
    KeyId   id   = 0;
};

// The ports of one life.
struct PcPorts {
    IMotionEvents& motion;
    ITamperEvents& tamper;
    IPowerEvents&  power;
};


// The device as the control port reports it.
struct PcStatus {
    unsigned    life = 0;
    bool        asleep = false;
    uint64_t    wakeAtUs = 0;   // 0: no timer.
    std::string state = "?";
    std::string movement = "?";
    std::string power = "?";
    std::string lastEvent;
    unsigned    outbox = 0;
    unsigned    bootEpoch = 0;
    std::string lastExchange;
};

class PcWorld {
public:
    // The life's ports, from its start to its sleep. Attaching puts what
    // changed while no life could see it: the motion that woke the device, a
    // cut loop not yet reported, the external power and battery level changed.
    void attach(const PcPorts& ports);
    void detach();

    // Deep sleep: waits for the plan's timer or an armed wake source (the
    // plan's times are the steady clock's microseconds); returns the
    // WakeReason bits. A reset or power off ends the process meanwhile.
    void fallAsleep(const SleepPlan& plan);
    uint32_t sleepUntilWake();

    // The control port's commands.
    void setMoving(bool moving);
    void setKey(std::optional<PcKey> key);
    void setKeySearchBroken(bool broken);
    void setLoop(Antenna antenna, bool cut);
    void setBatteryReserve(bool reserve);
    void setExternalPower(bool on);

    // The sensors' side.
    void setSensorMode(SensorMode mode);
    std::optional<PcKey> key() const;
    bool keySearchBroken() const;
    // Waits until the key or the search's health changes, or the time passes.
    void waitForKeyChange(std::chrono::milliseconds bound);
    void retireBrokenLoops();
    bool externalPower() const;
    bool canUpdate() const;

    // The status, written by the life, read by the control port.
    template <class Write>
    void updateStatus(Write&& write)
    {
        std::lock_guard<std::mutex> g(m_);
        write(status_);
    }
    PcStatus status() const;

private:
    bool motionMatches() const;   // Under m_.
    void wake(uint32_t reason);   // Under m_.

    struct Loop {
        bool cut = false;
        bool retired = false;
        bool pending = false;   // Cut while no life could report it.
    };

    mutable std::mutex      m_;
    std::condition_variable cv_;
    std::condition_variable keyChanged_;
    std::optional<PcPorts>   ports_;
    std::optional<SleepPlan> sleepPlan_;
    uint32_t                 wakeReasons_ = 0;

    bool                 moving_ = false;
    bool                 motionPending_ = false;   // A wake by motion, reported at the start.
    SensorMode           mode_ = SensorMode::Off;
    std::optional<PcKey> key_;
    bool                 keySearchBroken_ = false;
    Loop                 loops_[2];
    bool                 reserve_ = false;
    bool                 batteryPending_ = false;
    bool                 externalPower_ = false;
    bool                 externalPending_ = false;
    PcStatus             status_;
};

} // namespace ubisum::hostdevice
