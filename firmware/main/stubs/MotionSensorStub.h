// Temporary: removed when the motion sensor driver lands.
#pragma once
#include "core/ILog.h"
#include "core/IMotionSensor.h"

namespace ubisum {

class MotionSensorStub : public IMotionSensor {
public:
    explicit MotionSensorStub(ILog& log) : log_(log) {}

    void setMode(SensorMode mode, SensorProfile profile) override
    {
        log_.info("sensor", "would set %s, %s", sensorModeName(mode), sensorProfileName(profile));
    }

private:
    ILog& log_;
};

} // namespace ubisum
