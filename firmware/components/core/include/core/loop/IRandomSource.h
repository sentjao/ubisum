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
// Called inside the recorder's critical section, so it must not wait: on the
// board the cycle counter mixed with esp_random(), both register reads. The
// cycle counter alone would repeat at the same point of every boot. On the
// host a fake.
class IRandomSource : Interface {
public:
    virtual ~IRandomSource() = default;
    virtual uint32_t next32() = 0;
};

} // namespace ubisum
