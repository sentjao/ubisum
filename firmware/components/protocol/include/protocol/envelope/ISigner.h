#pragma once
#include "core/Interface.h"
#include "protocol/envelope/Sha256Stream.h"
#include <array>
#include <cstdint>
#include <optional>

namespace ubisum::envelope {

// An ES256 signature: r and s, 32 bytes each, not DER.
using EcdsaSignature = std::array<uint8_t, 64>;

// Signs with the device key. Deterministic (RFC 6979): the same hash always
// gives the same signature; a randomized one is a bug.
class ISigner : Interface {
public:
    virtual ~ISigner() = default;

    // The signature of a SHA-256 hash, or nothing when the key cannot sign.
    virtual std::optional<EcdsaSignature> sign(const Sha256Hash& hash) = 0;
};

} // namespace ubisum::envelope
