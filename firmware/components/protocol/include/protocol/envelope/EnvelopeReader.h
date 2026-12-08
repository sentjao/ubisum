#pragma once
#include "protocol/envelope/ICloudKeyStore.h"
#include <cstdint>
#include <expected>
#include <span>

namespace ubisum::envelope {

// Why a reply's envelope is refused. Every case is a class-1 failure of the
// exchange: nothing signed was read, so nothing of the payload is.
enum class EnvelopeFault {
    TooLarge,          // longer than the reply limit
    Malformed,         // not CBOR; not tag 18 alone; not an array of four; an element of the wrong type; a detached payload
    ProtectedHeader,   // not exactly {1: -7, 4: kid of 16 bytes} by meaning
    UnprotectedHeader, // not the empty map
    TrailingBytes,     // bytes after the message
    UnknownKid,        // no cloud key has this kid
    BadSignature,      // not 64 bytes, or not verifying
};

// Verifies a reply's COSE_Sign1: the size, the shape (tag 18, four elements,
// the headers by meaning, nothing after), the key found by kid, then the
// signature by stock t_cose (ES256 only, tag required). Only then is the
// payload handed out: a view inside the verified message.
class EnvelopeReader {
public:
    explicit EnvelopeReader(const ICloudKeyStore& keys);

    std::expected<std::span<const uint8_t>, EnvelopeFault> read(std::span<const uint8_t> message) const;

private:
    const ICloudKeyStore& keys_;
};

} // namespace ubisum::envelope
