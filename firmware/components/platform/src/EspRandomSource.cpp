#include "platform/EspRandomSource.h"
#include "esp_cpu.h"
#include "esp_random.h"

namespace ubisum {

uint32_t EspRandomSource::next32()
{
    // The golden-ratio multiplier spreads the cycle count over all 32 bits.
    const uint32_t cycles = static_cast<uint32_t>(esp_cpu_get_cycle_count());
    return esp_random() ^ (cycles * 0x9E37'79B9u);
}

} // namespace ubisum
