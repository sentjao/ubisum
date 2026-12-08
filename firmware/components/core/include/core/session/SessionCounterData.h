#pragma once
#include <cstdint>

namespace ubisum {

// The magic is the format: a record of another layout reads as 0.
inline constexpr uint32_t kSessionCounterMagic = 0x5E550001;

// RTC_NOINIT_ATTR on the board: survives deep sleep, a panic, the watchdog
// and a brownout, so the retry keeps its step on the ladder through them;
// garbage after a power loss, caught by the magic and the CRC.
struct SessionCounterData {
    uint32_t magic                 = 0;
    uint32_t failedOnNetworkInARow = 0;
    uint32_t crc                   = 0;  // CRC-32 of every byte before it.
};

} // namespace ubisum
