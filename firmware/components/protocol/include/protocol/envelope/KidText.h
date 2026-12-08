#pragma once
#include "protocol/envelope/Kid.h"
#include <array>
#include <cstddef>

namespace ubisum::envelope {

// A kid as the GUID's text: 8-4-4-4-12 lower-case hex digits, the bytes in
// the order they are stored. For the logs; the wire carries the 16 bytes.
class KidText {
public:
    static constexpr size_t kLength = 36;
    using Text = std::array<char, kLength + 1>;   // With the terminating zero.

    KidText() = delete;

    static Text format(const Kid& kid);
};

} // namespace ubisum::envelope
