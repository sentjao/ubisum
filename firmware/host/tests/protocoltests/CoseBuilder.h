#pragma once
// COSE_Sign1 messages of any shape, signed for real, so that a reader test
// fails a message for its shape alone and never for its signature.
#include "SampleFiles.h"
#include <psa/crypto.h>
#include <string>

namespace ubisum::tests {

// A CBOR byte string's head, in its shortest form.
inline Bytes byteStringHead(size_t length)
{
    if (length < 24)
        return {static_cast<uint8_t>(0x40 | length)};
    if (length < 256)
        return {0x58, static_cast<uint8_t>(length)};
    return {0x59, static_cast<uint8_t>(length >> 8), static_cast<uint8_t>(length & 0xff)};
}

inline Bytes byteString(const Bytes& content)
{
    Bytes encoded = byteStringHead(content.size());
    encoded.insert(encoded.end(), content.begin(), content.end());
    return encoded;
}

inline Bytes concat(std::initializer_list<Bytes> parts)
{
    Bytes all;
    for (const Bytes& part : parts)
    {
        all.insert(all.end(), part.begin(), part.end());
    }
    return all;
}

// The ES256 signature of Sig_structure1 = ["Signature1", protected, h'', payload].
inline Bytes signatureOf(const Bytes& protectedMap, const Bytes& payload, psa_key_id_t key)
{
    const std::string context = "Signature1";
    const Bytes signingInput = concat({{0x84, 0x6a}, Bytes(context.begin(), context.end()), byteString(protectedMap), {0x40}, byteString(payload)});
    Bytes  hash(32);
    size_t length = 0;
    EXPECT_EQ(psa_hash_compute(PSA_ALG_SHA_256, signingInput.data(), signingInput.size(), hash.data(), hash.size(), &length), PSA_SUCCESS);
    Bytes signature(64);
    EXPECT_EQ(psa_sign_hash(key, PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256), hash.data(), hash.size(), signature.data(), signature.size(), &length), PSA_SUCCESS);
    return signature;
}

// The parts of a message, each as raw CBOR except the protected map, which is
// wrapped in its byte string and signed as such.
struct CoseParts {
    Bytes tag         = {0xd2};
    Bytes arrayHead   = {0x84};
    Bytes protectedMap;
    Bytes unprotected = {0xa0};
    Bytes payload;
    Bytes trailing;
};

inline Bytes buildMessage(const CoseParts& parts, psa_key_id_t key)
{
    return concat({parts.tag, parts.arrayHead, byteString(parts.protectedMap), parts.unprotected, byteString(parts.payload),
                   byteString(signatureOf(parts.protectedMap, parts.payload, key)), parts.trailing});
}

// The canonical protected map: {1: -7, 4: kid}.
inline Bytes canonicalProtected(const Bytes& kid)
{
    return concat({{0xa2, 0x01, 0x26, 0x04, 0x50}, kid});
}

} // namespace ubisum::tests
