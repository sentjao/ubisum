#pragma once
#include "core/Interface.h"
#include <cstdint>

namespace ubisum {

// An unpredictable 32-bit number, for one purpose only: the id of an UNKNOWN
// life of the fault record (A2b review, R6-2) -- the life counter in NVS could
// not be read, or the record went bad in the middle of a life, where flash
// cannot be written. Ordinary lives take their number from the counter
// (IRecordLifeCounter), never from here: without the radio the ESP32-S3
// random source is weak (spec change log 4.11).
//
// Called inside the recorder's critical section, so it must never block on
// synchronization (no lock, no queue, no other task) and never allocate. A
// short bounded busy-wait is allowed: on the board this is the cycle counter
// mixed with esp_random(), and esp_random() busy-waits for fresh entropy --
// under 100 CPU cycles, as the ESP-IDF documentation states (to be confirmed
// for 6.1 and measured on the board). Without the radio its output is only
// pseudo-random; mixing in the cycle counter helps, and with the high bit
// forced two unknown lives collide with probability 1 / 2^31 -- accepted for a
// path a board takes a few times in its life, if ever. The cycle counter
// alone would repeat at the same point of every boot. On the host a fake.
class IRandomSource : Interface {
public:
    virtual ~IRandomSource() = default;
    virtual uint32_t next32() = 0;
};

} // namespace ubisum
