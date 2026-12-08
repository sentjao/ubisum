#pragma once
#include "protocol/envelope/BatchDigest.h"
#include "protocol/envelope/ISigner.h"
#include "protocol/envelope/Kid.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::envelope {

// A batch as sent: the COSE_Sign1 message, and the digest its reply must carry.
struct SignedBatch {
    std::span<const uint8_t> message;
    BatchDigest              digest;
};

// Builds the batch's COSE_Sign1 around a payload already in the request
// buffer, without copying it: the tag, the array, the protected header
// {1: -7, 4: kid}, the empty unprotected header and the payload's length go
// just before the payload; the signature just after it. Signs through the
// ISigner; computes the batch digest from the same bytes.
class EnvelopeWriter {
public:
    // The most bytes the envelope puts before the payload, and after it.
    static constexpr size_t kMaxPrefix = 28;
    static constexpr size_t kSuffix    = 66;

    EnvelopeWriter(ISigner& signer, const Kid& kid);

    // Nothing when the prefix or the signature does not fit around the
    // payload, or the signer or the hash fails. The message lies inside the
    // buffer and stays valid until the buffer is written again.
    std::optional<SignedBatch> write(std::span<uint8_t> buffer, size_t payloadOffset, size_t payloadLength);

private:
    ISigner& signer_;
    Kid      kid_;
};

} // namespace ubisum::envelope
