#pragma once
#include "core/Interface.h"
#include <cstdint>

namespace ubisum {

// An unpredictable 32-bit number, for one purpose only: the id of an UNKNOWN
// life of the fault record -- the life counter in NVS could not be read, or
// the record went bad in the middle of a life, where flash cannot be written.
// Ordinary lives take their number from the counter (IRecordLifeCounter),
// never from here: without the radio the ESP32-S3 random source is weak.
//
// Called only when an unknown life begins, inside the recorder's critical
// section, so it must never block on synchronization (no lock, no queue, no
// other task) and never allocate. A bounded busy-wait is allowed: on the board
// this is the cycle counter mixed with esp_random(), and esp_random() waits
// until fresh entropy is in, keeping its reads under 15-75 kHz depending on
// the chip -- up to about 70 us per call, with interrupts off on that core.
// That is accepted for the two paths that call it: at start-up, before any
// fault source runs, nothing waits for the section; a record that went bad in
// the middle of a life already means broken memory. To be measured on the
// board. The cycle counter alone would repeat at the same point of every boot.
//
// With the high bit forced, 31 bits are left: two unknown lives collide with
// probability 1 / 2^31 only if the numbers are independent and uniform.
// Without the radio esp_random() is only pseudo-random, so the real figure is
// worse and not known. Accepted: an unknown life is rare, and its high bit
// already tells the server the board is faulty. On the host a fake.
class IRandomSource : Interface {
public:
    virtual ~IRandomSource() = default;
    virtual uint32_t next32() = 0;
};

} // namespace ubisum
