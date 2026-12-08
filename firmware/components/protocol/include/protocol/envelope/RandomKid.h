#pragma once
#include "protocol/envelope/Kid.h"

namespace ubisum::envelope {

// A random GUID (version 4, RFC 9562 section 5.4) from 16 random bytes: the
// version's four bits and the variant's two are set, every other bit is kept.
class RandomKid {
public:
    RandomKid() = delete;

    static Kid fromRandom(Kid bytes);
};

} // namespace ubisum::envelope
