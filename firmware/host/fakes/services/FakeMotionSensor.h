#pragma once
#include "CallJournal.h"
#include "core/IMotionSensor.h"
#include <functional>

namespace ubisum::fakes {

class FakeMotionSensor : public IMotionSensor {
public:
    explicit FakeMotionSensor(CallJournal& j) : j_(j) {}
    void setMode(SensorMode m, SensorProfile p) override {
        j_.add("sensor(%s,%s)", sensorModeName(m), sensorProfileName(p));
        mode = m;
        profile = p;
        if (onSetMode)
        {
            onSetMode(m, p);
        }
    }
    SensorMode    mode = SensorMode::Off;
    SensorProfile profile = SensorProfile::Guard;
    // Optional: the sensor reacts to a new mode, e.g. posts a motion event to
    // its port while the machine is still handling (assembly tests).
    std::function<void(SensorMode, SensorProfile)> onSetMode;

private:
    CallJournal& j_;
};

} // namespace ubisum::fakes
