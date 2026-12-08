#pragma once
#include <array>
#include <cstdint>

namespace ubisum::envelope {

// What a reply proves it answers: the first 16 bytes of SHA-256 over the
// CBOR array of the batch's protected header, payload and signature, each
// as sent.
struct BatchDigest {
    std::array<uint8_t, 16> bytes = {};

    bool operator==(const BatchDigest&) const = default;
};

} // namespace ubisum::envelope
