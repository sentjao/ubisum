#pragma once
#include <cstdint>

namespace ubisum {

// "Currently handling event X in position Y", written ahead of each handle()
// so that after a watchdog reset the report can say where it hung (G7).
struct Breadcrumb {
    uint32_t magic = 0;
    uint16_t eventType = 0;
    uint8_t  state = 0, movement = 0, power = 0;
    bool     active = false;
    uint32_t crc = 0;
};

static_assert(sizeof(Breadcrumb) == 16, "Breadcrumb RTC layout changed");

} // namespace ubisum
