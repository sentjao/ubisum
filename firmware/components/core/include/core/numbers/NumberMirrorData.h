#pragma once
#include <cstdint>

namespace ubisum {

// The magic is the format: a record of another layout reads as no copy.
inline constexpr uint32_t kNumberMirrorMagic = 0x4E554D01;

// The numbers' second copy, by NumberKind; 0 = none. RTC_NOINIT_ATTR on the
// board: survives deep sleep, a panic, the watchdog and a brownout, so an
// unreadable or unwritten NVS record does not stop the numbering; garbage
// after a power loss, caught by the magic and the CRC.
struct NumberMirrorData {
    uint32_t magic     = 0;
    uint32_t values[3] = {};
    uint32_t crc       = 0;  // CRC-32 of every byte before it.
};

} // namespace ubisum
