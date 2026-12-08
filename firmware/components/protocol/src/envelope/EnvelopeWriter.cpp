#include "protocol/envelope/EnvelopeWriter.h"
#include "protocol/batch/BatchWriter.h"
#include "protocol/constants/ProtocolLimits.h"
#include "protocol/envelope/Sha256Stream.h"
#include <qcbor/qcbor_encode.h>
#include <algorithm>
#include <array>

namespace ubisum::envelope {

namespace {

// d2: tag 18, COSE_Sign1; 84: an array of four.
constexpr std::array<uint8_t, 2> kTagAndArray = {0xd2, 0x84};
// 55: a byte string of 21 holding a2 (a map of two), 01 26 (alg: -7, ES256),
// 04 50 (kid: a byte string of 16); the kid's 16 bytes follow.
constexpr std::array<uint8_t, 6> kProtectedBeforeKid = {0x55, 0xa2, 0x01, 0x26, 0x04, 0x50};
constexpr size_t                 kProtectedSize      = kProtectedBeforeKid.size() + 16;
// The empty map.
constexpr uint8_t kUnprotected = 0xa0;
// 58 40: a byte string of 64.
constexpr std::array<uint8_t, 2> kSignatureHead = {0x58, 0x40};
// Sig_structure1's start: 84 (an array of four), 6a "Signature1".
constexpr std::array<uint8_t, 12> kSigStructureStart = {0x84, 0x6a, 'S', 'i', 'g', 'n', 'a', 't', 'u', 'r', 'e', '1'};
// Sig_structure1's external data: the empty byte string.
constexpr std::array<uint8_t, 1> kNoExternalData = {0x40};
// The digest's array: protected, payload and signature.
constexpr std::array<uint8_t, 1> kDigestArray = {0x83};

constexpr size_t kPrefixBeforePayloadHead = kTagAndArray.size() + kProtectedSize + 1;

static_assert(EnvelopeWriter::kSuffix == kSignatureHead.size() + sizeof(EcdsaSignature));
// A payload of 256 to 65535 bytes has a 3-byte length: the longest prefix.
static_assert(EnvelopeWriter::kMaxPrefix == kPrefixBeforePayloadHead + 3);
static_assert(EnvelopeWriter::kMaxPrefix + EnvelopeWriter::kSuffix == constants::kEnvelopeOverhead);
static_assert(batch::BatchWriter::kPayloadOffset == EnvelopeWriter::kMaxPrefix);

} // namespace

EnvelopeWriter::EnvelopeWriter(ISigner& signer, const Kid& kid)
    : signer_(signer)
    , kid_(kid)
{
}

std::optional<SignedBatch> EnvelopeWriter::write(std::span<uint8_t> buffer, size_t payloadOffset, size_t payloadLength)
{
    if (payloadOffset > buffer.size() || payloadLength > buffer.size() - payloadOffset)
        return std::nullopt;
    if (buffer.size() - payloadOffset - payloadLength < kSuffix)
        return std::nullopt;

    // The payload's byte-string head, in its shortest form.
    std::array<uint8_t, QCBOR_HEAD_BUFFER_SIZE> headBuffer = {};
    const UsefulBufC head = QCBOREncode_EncodeHead(UsefulBuf{headBuffer.data(), headBuffer.size()},
                                                   CBOR_MAJOR_TYPE_BYTE_STRING, 0, payloadLength);
    if (UsefulBuf_IsNULLC(head))
        return std::nullopt;
    const size_t prefixSize = kPrefixBeforePayloadHead + head.len;
    if (prefixSize > payloadOffset)
        return std::nullopt;

    // The prefix, ending where the payload starts.
    const size_t start = payloadOffset - prefixSize;
    uint8_t*     out   = buffer.data() + start;
    out = std::copy(kTagAndArray.begin(), kTagAndArray.end(), out);
    out = std::copy(kProtectedBeforeKid.begin(), kProtectedBeforeKid.end(), out);
    out = std::copy(kid_.begin(), kid_.end(), out);
    *out++ = kUnprotected;
    std::copy_n(static_cast<const uint8_t*>(head.ptr), head.len, out);

    const auto protectedBytes  = std::span<const uint8_t>(buffer).subspan(start + kTagAndArray.size(), kProtectedSize);
    const size_t headOffset    = payloadOffset - head.len;
    const auto headAndPayload  = std::span<const uint8_t>(buffer).subspan(headOffset, head.len + payloadLength);

    // The signature over Sig_structure1 = ["Signature1", protected, h'', payload].
    Sha256Stream signingInput;
    signingInput.update(kSigStructureStart);
    signingInput.update(protectedBytes);
    signingInput.update(kNoExternalData);
    signingInput.update(headAndPayload);
    const std::optional<Sha256Hash> hash = signingInput.finish();
    if (!hash)
        return std::nullopt;
    const std::optional<EcdsaSignature> signature = signer_.sign(*hash);
    if (!signature)
        return std::nullopt;

    out = buffer.data() + payloadOffset + payloadLength;
    out = std::copy(kSignatureHead.begin(), kSignatureHead.end(), out);
    std::copy(signature->begin(), signature->end(), out);

    // The digest over [protected, payload, signature]: the message without
    // its tag and unprotected header.
    Sha256Stream digestInput;
    digestInput.update(kDigestArray);
    digestInput.update(protectedBytes);
    digestInput.update(std::span<const uint8_t>(buffer).subspan(headOffset, head.len + payloadLength + kSuffix));
    const std::optional<Sha256Hash> digestHash = digestInput.finish();
    if (!digestHash)
        return std::nullopt;

    SignedBatch signedBatch;
    signedBatch.message = std::span<const uint8_t>(buffer).subspan(start, prefixSize + payloadLength + kSuffix);
    std::copy_n(digestHash->begin(), signedBatch.digest.bytes.size(), signedBatch.digest.bytes.begin());
    return signedBatch;
}

} // namespace ubisum::envelope
