#pragma once
#include "core/Interface.h"
#include "core/LoadOutcome.h"
#include <cstdint>

namespace ubisum {

// The numbers the device keeps across resets.
enum class NumberKind : uint8_t {
    SeqIssuedUpTo,      // The item numbers reserved so far ("issued up to N").
    BatchIdIssuedUpTo,  // The batch numbers reserved so far.
    BootEpoch,          // The start counter.
};

// Where the numbers live: NVS on the board. One value per kind.
class INumberStore : Interface {
public:
    virtual ~INumberStore() = default;

    // Found: `value` holds it. Absent: never written (a clean chip). Failed:
    // the store cannot be read; `value` is untouched.
    virtual LoadOutcome load(NumberKind kind, uint32_t& value) = 0;

    // false when the value was not written.
    virtual bool save(NumberKind kind, uint32_t value) = 0;
};

} // namespace ubisum
