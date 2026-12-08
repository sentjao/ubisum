#pragma once
#include "core/outbox/OutboxEntry.h"
#include <cstddef>
#include <cstdint>

namespace ubisum {

// The F1 outbox's items. At least the protected maximum (a HELLO from before
// the binding, the Binding HELLO, the latest HELLO after it, the fault-report
// marker) plus one, so that a full record always holds a HEARTBEAT to evict.
inline constexpr size_t kOutboxCapacity = 8;
inline constexpr size_t kOutboxProtectedMaximum = 4;
static_assert(kOutboxCapacity >= kOutboxProtectedMaximum + 1);

// The magic is the format: a record of another layout reads as empty.
inline constexpr uint32_t kOutboxRecordMagic = 0x0B0F0001;

// RTC_NOINIT_ATTR on the board: survives deep sleep, a panic, the watchdog
// and a brownout; garbage after a power loss, caught by the magic and the CRC.
// The entries are in creation order.
struct OutboxRecordData {
    uint32_t    magic              = 0;
    uint32_t    count              = 0;
    uint32_t    evictedHeartbeats  = 0;
    uint32_t    replacedHellos     = 0;
    OutboxEntry entries[kOutboxCapacity] = {};
    uint32_t    crc                = 0;   // CRC-32 of every byte before it.
};

} // namespace ubisum
