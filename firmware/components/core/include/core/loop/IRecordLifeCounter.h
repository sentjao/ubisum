#pragma once
#include "core/Interface.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// Hands out the number of the next life of the fault record (decision 4.11 of
// the spec change log, 26.10). A life begins when the recorder starts an empty
// record: after a power loss wiped RTC memory, or when the record was found
// corrupt. The number goes into the record as recordId; the server keys fault
// rows by (device, recordId, faultId), so a new life must never reuse an old
// number, or its rows would be thrown away as repeats.
//
// A persistent counter, not a random number: without the radio the ESP32-S3
// random source is not reliable, and a weak one could hand out the same number
// after every power loss -- a silent loss the host tests could not catch. On
// the board this is one NVS key, written only when a life begins (a handful of
// times in a device's service life). On the host a fake.
class IRecordLifeCounter : Interface {
public:
    virtual ~IRecordLifeCounter() = default;

    // Takes the next number and stores it before returning, so a reset right
    // after cannot hand it out again. Empty if the store cannot be read or
    // written (a broken flash: the board is replaced, decision 4.13).
    virtual std::optional<uint32_t> takeNext() = 0;
};

} // namespace ubisum
