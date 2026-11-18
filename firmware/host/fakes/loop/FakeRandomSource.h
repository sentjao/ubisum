#pragma once
#include "core/loop/IRandomSource.h"

#include <cstdint>

namespace ubisum::fakes {

// A different number on every call, from a settable start (a Weyl sequence:
// the step is odd, so no number repeats for 2^32 calls).
class FakeRandomSource : public IRandomSource {
public:
    uint32_t next = 0x1234ABCDu;
    int calls = 0;
    uint32_t next32() override
    {
        ++calls;
        const uint32_t n = next;
        next += 0x9E3779B9u;
        return n;
    }
};

} // namespace ubisum::fakes
