#pragma once
#include "core/Interface.h"
#include <cstdint>

namespace ubisum {

enum class SensorMode : uint8_t {
    Off,
    WaitStart,  // Wake on the start of movement.
    WaitStop,   // Wake on the end of movement.
};

// Filter settings of the sensor (HLD section 9). Guard rejects bumps of a
// parked bike; Ride separates starts and stops while riding.
enum class SensorProfile : uint8_t { Guard, Ride };

struct SensorSetting {
    SensorMode    mode;
    SensorProfile profile;
    friend constexpr bool operator==(const SensorSetting&, const SensorSetting&) = default;
};

// Motion sensor driver.
class IMotionSensor : Interface {
public:
    virtual ~IMotionSensor() = default;
    virtual void setMode(SensorMode mode, SensorProfile profile) = 0;
};

const char* sensorModeName(SensorMode m);
const char* sensorProfileName(SensorProfile p);

} // namespace ubisum
