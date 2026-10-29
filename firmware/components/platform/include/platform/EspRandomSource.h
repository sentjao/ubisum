#pragma once
#include "core/loop/IRandomSource.h"

namespace ubisum {

// The cycle counter mixed with the chip's random number generator. Only for
// the id of an unknown life of the fault record. esp_random() may wait for
// fresh entropy, up to about 70 us.
class EspRandomSource : public IRandomSource {
public:
    uint32_t next32() override;
};

} // namespace ubisum
