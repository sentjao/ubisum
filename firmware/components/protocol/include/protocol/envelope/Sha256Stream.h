#pragma once
#include <psa/crypto.h>
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::envelope {

using Sha256Hash = std::array<uint8_t, 32>;

// SHA-256 over PSA, fed piece by piece. A failed step makes every later step
// fail, so the caller checks once, at finish(). PSA Crypto must be
// initialised before the first object is used.
class Sha256Stream {
public:
    Sha256Stream();
    ~Sha256Stream();

    Sha256Stream(const Sha256Stream&) = delete;
    Sha256Stream& operator=(const Sha256Stream&) = delete;

    void update(std::span<const uint8_t> bytes);

    // The hash, or nothing when a step failed. Ends the stream.
    std::optional<Sha256Hash> finish();

private:
    psa_hash_operation_t operation_;
    bool                 failed_ = false;
};

} // namespace ubisum::envelope
