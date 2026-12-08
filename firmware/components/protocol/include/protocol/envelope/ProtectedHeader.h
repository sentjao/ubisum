#pragma once
#include "protocol/envelope/Kid.h"
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::envelope {

// The protected header of a received message, read by meaning: exactly the
// labels 1 (alg = -7, ES256) and 4 (kid, 16 bytes), each once, nothing after
// the map. The order of the labels and the length of an integer's or a byte
// string's encoding do not matter: the signature covers the bytes as sent.
class ProtectedHeader {
public:
    // The kid, or nothing when the header is not of that shape.
    static std::optional<Kid> read(std::span<const uint8_t> encodedMap);
};

} // namespace ubisum::envelope
