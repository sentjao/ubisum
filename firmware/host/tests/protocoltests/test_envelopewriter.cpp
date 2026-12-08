// The batch's envelope over the contract's vectors: the writer's message byte
// for byte, its digest, the deterministic signature, the kid's byte order.
#include "CoseBuilder.h"
#include "SampleFiles.h"
#include "TestKeys.h"
#include "protocol/batch/BatchWriter.h"
#include "protocol/constants/ProtocolLimits.h"
#include "protocol/envelope/EnvelopeReader.h"
#include "protocol/envelope/EnvelopeWriter.h"
#include <psa/crypto.h>
#include <t_cose/t_cose_sign1_verify.h>
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <string>

using namespace ubisum;
using namespace ubisum::envelope;
using namespace ubisum::tests;

namespace {

constexpr size_t kOffset = batch::BatchWriter::kPayloadOffset;

Kid toKid(const Bytes& bytes)
{
    Kid kid = {};
    std::copy_n(bytes.begin(), std::min(bytes.size(), kid.size()), kid.begin());
    return kid;
}

Bytes toBytes(std::span<const uint8_t> span)
{
    return Bytes(span.begin(), span.end());
}

Bytes sha256(const Bytes& input)
{
    Bytes  hash(32);
    size_t length = 0;
    EXPECT_EQ(psa_hash_compute(PSA_ALG_SHA_256, input.data(), input.size(), hash.data(), hash.size(), &length), PSA_SUCCESS);
    return hash;
}

class FailingSigner : public ISigner {
public:
    std::optional<EcdsaSignature> sign(const Sha256Hash&) override { return std::nullopt; }
};

class EnvelopeWriterTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        ASSERT_EQ(signer_.status(), PSA_SUCCESS);
    }

    // Writes the payload into the request buffer where the batch writer puts it.
    std::optional<SignedBatch> writeAtOffset(const Bytes& payload)
    {
        std::copy(payload.begin(), payload.end(), buffer_.begin() + kOffset);
        return writer_.write(buffer_, kOffset, payload.size());
    }

    PsaCrypto         psa_;
    const std::string vector_ = readSampleText("vectors/batch-envelope.json");
    const Bytes       kid_    = kidFromText(readSampleText("keys/test-device.kid"));
    TestSigner        signer_{privateScalarFromPem("keys/test-device.private.pem")};
    EnvelopeWriter    writer_{signer_, toKid(kid_)};
    std::array<uint8_t, constants::kRequestLimit> buffer_ = {};
};

} // namespace

// The committed vector, byte for byte, from the test device key and its payload.
TEST_F(EnvelopeWriterTest, WritesTheVectorByteForByte) {
    const std::optional<SignedBatch> written = writeAtOffset(jsonHex(vector_, "payload"));
    ASSERT_TRUE(written);
    EXPECT_EQ(toBytes(written->message), readSampleBytes("vectors/batch-envelope.bin"));
    EXPECT_EQ(toBytes(written->message), jsonHex(vector_, "message"));
}

// d2 84, the 21 bytes of the protected header, then the empty map.
TEST_F(EnvelopeWriterTest, WritesTheFixedShape) {
    const std::optional<SignedBatch> written = writeAtOffset(jsonHex(vector_, "payload"));
    ASSERT_TRUE(written);
    const Bytes message = toBytes(written->message);
    ASSERT_GT(message.size(), 25u);
    EXPECT_EQ(message[0], 0xd2);
    EXPECT_EQ(message[1], 0x84);
    EXPECT_EQ(Bytes(message.begin() + 2, message.begin() + 24), byteString(canonicalProtected(kid_)));
    EXPECT_EQ(message[24], 0xa0);
    EXPECT_EQ(Bytes(message.begin() + 3, message.begin() + 24), jsonHex(vector_, "protected_header"));
}

// The digest is the vector's, and the first 16 bytes of SHA-256 over the
// assembled array [protected, payload, signature].
TEST_F(EnvelopeWriterTest, DigestIsTheAssembledArraysHash) {
    const std::optional<SignedBatch> written = writeAtOffset(jsonHex(vector_, "payload"));
    ASSERT_TRUE(written);
    const Bytes digest(written->digest.bytes.begin(), written->digest.bytes.end());
    EXPECT_EQ(digest, jsonHex(vector_, "batch_digest"));
    const Bytes assembled = sha256(jsonHex(vector_, "batch_digest_input"));
    EXPECT_EQ(digest, Bytes(assembled.begin(), assembled.begin() + 16));
}

// Stock t_cose verifies the writer's output with the device's public key.
TEST_F(EnvelopeWriterTest, StockTcoseVerifiesTheOutput) {
    const Bytes payload = jsonHex(vector_, "payload");
    const std::optional<SignedBatch> written = writeAtOffset(payload);
    ASSERT_TRUE(written);
    VolatileKey publicKey = VolatileKey::publicKey(publicPointFromDer("keys/test-device.public.der"));
    ASSERT_EQ(publicKey.status(), PSA_SUCCESS);

    struct t_cose_key key = T_COSE_NULL_KEY;
    key.crypto_lib   = T_COSE_CRYPTO_LIB_PSA;
    key.k.key_handle = publicKey.id();
    struct t_cose_sign1_verify_ctx verifier;
    t_cose_sign1_verify_init(&verifier, T_COSE_OPT_TAG_REQUIRED);
    t_cose_sign1_set_verification_key(&verifier, key);
    struct q_useful_buf_c verified = NULL_Q_USEFUL_BUF_C;
    ASSERT_EQ(t_cose_sign1_verify(&verifier, q_useful_buf_c{written->message.data(), written->message.size()}, &verified, nullptr), T_COSE_SUCCESS);
    const auto* begin = static_cast<const uint8_t*>(verified.ptr);
    EXPECT_EQ(Bytes(begin, begin + verified.len), payload);
}

// A payload of 256 bytes or more has a 3-byte length: the longest prefix, the
// message starting at the buffer's first byte. The reader takes it back.
TEST_F(EnvelopeWriterTest, LongPayloadTakesTheWholePrefix) {
    Bytes payload(300);
    for (size_t i = 0; i < payload.size(); ++i)
    {
        payload[i] = static_cast<uint8_t>(i * 7);
    }
    const std::optional<SignedBatch> written = writeAtOffset(payload);
    ASSERT_TRUE(written);
    EXPECT_EQ(written->message.data(), buffer_.data());
    EXPECT_EQ(written->message.size(), payload.size() + constants::kEnvelopeOverhead);
    EXPECT_EQ(Bytes(buffer_.begin() + 25, buffer_.begin() + 28), (Bytes{0x59, 0x01, 0x2c}));

    const Bytes message = toBytes(written->message);
    const Bytes signature(message.end() - 64, message.end());
    const Bytes assembled = sha256(concat({{0x83}, byteString(canonicalProtected(kid_)), byteString(payload), byteString(signature)}));
    EXPECT_EQ(Bytes(written->digest.bytes.begin(), written->digest.bytes.end()), Bytes(assembled.begin(), assembled.begin() + 16));

    TestCloudKeyStore deviceKey;
    ASSERT_EQ(deviceKey.add(kid_, publicPointFromDer("keys/test-device.public.der")), PSA_SUCCESS);
    const auto read = EnvelopeReader(deviceKey).read(written->message);
    ASSERT_TRUE(read);
    EXPECT_EQ(toBytes(*read), payload);
}

// The deterministic guard: the same message signed twice is the same bytes.
TEST_F(EnvelopeWriterTest, SameMessageSameSignature) {
    const Bytes payload = jsonHex(vector_, "payload");
    const std::optional<SignedBatch> first = writeAtOffset(payload);
    ASSERT_TRUE(first);
    const Bytes firstMessage = toBytes(first->message);
    const std::optional<SignedBatch> second = writeAtOffset(payload);
    ASSERT_TRUE(second);
    EXPECT_EQ(toBytes(second->message), firstMessage);
}

// RFC 6979 A.2.5: the signer's deterministic ECDSA gives the published r and s.
TEST_F(EnvelopeWriterTest, Rfc6979Vector) {
    const std::string rfc = readSampleText("vectors/rfc6979-a25.json");
    TestSigner signer(jsonHex(rfc, "private_key"));
    ASSERT_EQ(signer.status(), PSA_SUCCESS);
    const std::string text = jsonString(rfc, "message_ascii");
    const Bytes digest = sha256(Bytes(text.begin(), text.end()));
    Sha256Hash hash = {};
    std::copy(digest.begin(), digest.end(), hash.begin());
    const std::optional<EcdsaSignature> signature = signer.sign(hash);
    ASSERT_TRUE(signature);
    EXPECT_EQ(Bytes(signature->begin(), signature->end()), concat({jsonHex(rfc, "r"), jsonHex(rfc, "s")}));
}

// A kid is the GUID's bytes as its text reads; the device's kid is the one in
// the vector's protected header.
TEST_F(EnvelopeWriterTest, KidGuidVector) {
    const std::string guid = readSampleText("vectors/kid-guid.json");
    EXPECT_EQ(kidFromText(jsonString(guid, "text")), jsonHex(guid, "wire_rfc9562"));
    EXPECT_EQ(kid_, jsonHex(vector_, "kid"));
}

// Nothing is written when the prefix or the signature does not fit, or the
// signer fails.
TEST_F(EnvelopeWriterTest, RefusesWhatDoesNotFit) {
    const Bytes payload(300, 0x11);
    EXPECT_FALSE(writer_.write(buffer_, kOffset - 1, payload.size()));
    EXPECT_FALSE(writer_.write(buffer_, buffer_.size() + 1, 0));
    EXPECT_FALSE(writer_.write(buffer_, kOffset, buffer_.size() - kOffset - EnvelopeWriter::kSuffix + 1));
    EXPECT_TRUE(writer_.write(buffer_, kOffset, buffer_.size() - kOffset - EnvelopeWriter::kSuffix));

    FailingSigner failing;
    EnvelopeWriter writer(failing, toKid(kid_));
    EXPECT_FALSE(writer.write(buffer_, kOffset, payload.size()));
}
