// The reply's envelope: the contract's vector accepted, the same header in
// other encodings accepted, and every shape the verdict table refuses
// refused as class 1 with its case. The refused messages are signed for
// real, so each fails for its shape alone.
#include "CoseBuilder.h"
#include "SampleFiles.h"
#include "TestKeys.h"
#include "protocol/constants/ProtocolLimits.h"
#include "protocol/envelope/EnvelopeReader.h"
#include <psa/crypto.h>
#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::envelope;
using namespace ubisum::tests;

namespace {

Bytes toBytes(std::span<const uint8_t> span)
{
    return Bytes(span.begin(), span.end());
}

class EnvelopeReaderTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        ASSERT_EQ(keys_.add(kid_, publicPointFromDer("keys/test-cloud.public.der")), PSA_SUCCESS);
        ASSERT_EQ(cloud_.status(), PSA_SUCCESS);
    }

    // A message signed by the test cloud key.
    Bytes signedByCloud(const CoseParts& parts) const { return buildMessage(parts, cloud_.id()); }

    CoseParts canonical() const
    {
        CoseParts parts;
        parts.protectedMap = canonicalProtected(kid_);
        parts.payload      = payload_;
        return parts;
    }

    std::expected<std::span<const uint8_t>, EnvelopeFault> read(const Bytes& message) const
    {
        return EnvelopeReader(keys_).read(message);
    }

    PsaCrypto         psa_;
    const std::string vector_  = readSampleText("vectors/reply-envelope.json");
    const Bytes       message_ = readSampleBytes("vectors/reply-envelope.bin");
    const Bytes       payload_ = jsonHex(vector_, "payload");
    const Bytes       kid_     = kidFromText(readSampleText("keys/test-cloud.kid"));
    TestCloudKeyStore keys_;
    VolatileKey       cloud_ = VolatileKey::privateKey(privateScalarFromPem("keys/test-cloud.private.pem"), PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256));
};

struct RefusedCase {
    std::string   name;
    Bytes         message;
    EnvelopeFault fault;
};

} // namespace

// The vector verifies; its payload is a view inside the message. Its s is
// high (above n/2): valid, never refused.
TEST_F(EnvelopeReaderTest, AcceptsTheVector) {
    const auto payload = read(message_);
    ASSERT_TRUE(payload);
    EXPECT_EQ(toBytes(*payload), payload_);
    EXPECT_GE(payload->data(), message_.data());
    EXPECT_LE(payload->data() + payload->size(), message_.data() + message_.size());
    EXPECT_GE(jsonHex(vector_, "s").at(0), 0x80);
}

// The builder's canonical message is the vector itself: the refused cases
// below differ from a real reply only where they mean to.
TEST_F(EnvelopeReaderTest, BuilderMakesTheVector) {
    EXPECT_EQ(signedByCloud(canonical()), message_);
}

// The protected header is read by meaning: the labels in the order 4, 1, and
// an integer or a length in a longer form, are the same header.
TEST_F(EnvelopeReaderTest, AcceptsTheHeaderInOtherEncodings) {
    const std::vector<std::pair<std::string, Bytes>> encodings = {
        {"labels 4, 1", concat({{0xa2, 0x04, 0x50}, kid_, {0x01, 0x26}})},
        {"alg -7 in two bytes", concat({{0xa2, 0x01, 0x38, 0x06, 0x04, 0x50}, kid_})},
        {"label 1 in two bytes", concat({{0xa2, 0x18, 0x01, 0x26, 0x04, 0x50}, kid_})},
        {"kid's length in two bytes", concat({{0xa2, 0x01, 0x26, 0x04, 0x58, 0x10}, kid_})},
        {"map's length in two bytes", concat({{0xb8, 0x02, 0x01, 0x26, 0x04, 0x50}, kid_})},
    };
    for (const auto& [name, protectedMap] : encodings)
    {
        SCOPED_TRACE(name);
        CoseParts parts    = canonical();
        parts.protectedMap = protectedMap;
        const Bytes message = signedByCloud(parts);
        const auto  payload = read(message);
        ASSERT_TRUE(payload);
        EXPECT_EQ(toBytes(*payload), payload_);
    }
}

TEST_F(EnvelopeReaderTest, RefusesEachCaseOfTheTable) {
    std::vector<RefusedCase> cases;
    const auto add = [&cases](std::string name, Bytes message, EnvelopeFault fault) {
        cases.push_back({std::move(name), std::move(message), fault});
    };
    const auto withParts = [this](auto change) {
        CoseParts parts = canonical();
        change(parts);
        return signedByCloud(parts);
    };
    const auto withProtected = [&withParts](Bytes protectedMap) {
        return withParts([&protectedMap](CoseParts& parts) { parts.protectedMap = protectedMap; });
    };

    // The size.
    add("one byte above the reply limit", Bytes(constants::kReplyLimit + 1, 0), EnvelopeFault::TooLarge);

    // CBOR, the tag, the array, the elements' types.
    add("empty", {}, EnvelopeFault::Malformed);
    add("not CBOR", {0xff}, EnvelopeFault::Malformed);
    add("no tag", Bytes(message_.begin() + 1, message_.end()), EnvelopeFault::Malformed);
    add("tag 98", concat({{0xd8, 0x62}, Bytes(message_.begin() + 1, message_.end())}), EnvelopeFault::Malformed);
    add("tag 18 under another tag", concat({{0xc1}, message_}), EnvelopeFault::Malformed);
    add("an array of three", withParts([](CoseParts& parts) { parts.arrayHead = {0x83}; }), EnvelopeFault::Malformed);
    add("an array of five", concat({{0xd2, 0x85}, Bytes(message_.begin() + 2, message_.end()), {0x00}}), EnvelopeFault::Malformed);
    add("not an array", concat({{0xd2, 0xa0}}), EnvelopeFault::Malformed);
    add("a cut message", Bytes(message_.begin(), message_.end() - 1), EnvelopeFault::Malformed);
    {
        // The payload detached: nil in its place.
        const Bytes signature(message_.end() - 66, message_.end());
        add("a detached payload", concat({{0xd2, 0x84}, byteString(canonicalProtected(kid_)), {0xa0, 0xf6}, signature}), EnvelopeFault::Malformed);
        add("the protected header not wrapped", concat({{0xd2, 0x84}, canonicalProtected(kid_), {0xa0}, byteString(payload_), signature}), EnvelopeFault::Malformed);
        add("the unprotected header not a map", concat({{0xd2, 0x84}, byteString(canonicalProtected(kid_)), {0x40}, byteString(payload_), signature}), EnvelopeFault::Malformed);
        add("the signature not a byte string", concat({{0xd2, 0x84}, byteString(canonicalProtected(kid_)), {0xa0}, byteString(payload_), {0x00}}), EnvelopeFault::Malformed);
    }

    // The protected header by meaning.
    add("a third label", withProtected(concat({{0xa3, 0x01, 0x26, 0x04, 0x50}, kid_, {0x03, 0x00}})), EnvelopeFault::ProtectedHeader);
    add("crit", withProtected(concat({{0xa3, 0x01, 0x26, 0x02, 0x81, 0x01, 0x04, 0x50}, kid_})), EnvelopeFault::ProtectedHeader);
    add("no kid", withProtected({0xa1, 0x01, 0x26}), EnvelopeFault::ProtectedHeader);
    add("no alg", withProtected(concat({{0xa1, 0x04, 0x50}, kid_})), EnvelopeFault::ProtectedHeader);
    add("empty header", withProtected({}), EnvelopeFault::ProtectedHeader);
    add("empty map", withProtected({0xa0}), EnvelopeFault::ProtectedHeader);
    add("alg ES384 (-35)", withProtected(concat({{0xa2, 0x01, 0x38, 0x22, 0x04, 0x50}, kid_})), EnvelopeFault::ProtectedHeader);
    add("alg as text", withProtected(concat({{0xa2, 0x01, 0x65, 'E', 'S', '2', '5', '6', 0x04, 0x50}, kid_})), EnvelopeFault::ProtectedHeader);
    add("kid of 15 bytes", withProtected(concat({{0xa2, 0x01, 0x26, 0x04, 0x4f}, Bytes(kid_.begin(), kid_.end() - 1)})), EnvelopeFault::ProtectedHeader);
    add("kid of 17 bytes", withProtected(concat({{0xa2, 0x01, 0x26, 0x04, 0x51}, kid_, {0x00}})), EnvelopeFault::ProtectedHeader);
    add("kid as text", withProtected(concat({{0xa2, 0x01, 0x26, 0x04, 0x70}, kid_})), EnvelopeFault::ProtectedHeader);
    add("alg twice", withProtected(concat({{0xa3, 0x01, 0x26, 0x01, 0x26, 0x04, 0x50}, kid_})), EnvelopeFault::ProtectedHeader);
    add("kid twice", withProtected(concat({{0xa3, 0x01, 0x26, 0x04, 0x50}, kid_, {0x04, 0x50}, kid_})), EnvelopeFault::ProtectedHeader);
    add("a text label", withProtected(concat({{0xa2, 0x63, 'a', 'l', 'g', 0x26, 0x04, 0x50}, kid_})), EnvelopeFault::ProtectedHeader);
    add("a byte after the map", withProtected(concat({canonicalProtected(kid_), {0x00}})), EnvelopeFault::ProtectedHeader);
    add("not a map", withProtected({0x80}), EnvelopeFault::ProtectedHeader);

    // The unprotected header.
    add("kid in both headers", withParts([this](CoseParts& parts) { parts.unprotected = concat({{0xa1, 0x04, 0x50}, kid_}); }), EnvelopeFault::UnprotectedHeader);
    add("alg unprotected", withParts([](CoseParts& parts) { parts.unprotected = {0xa1, 0x01, 0x26}; }), EnvelopeFault::UnprotectedHeader);

    // Nothing after the message.
    add("a trailing byte", concat({message_, {0x00}}), EnvelopeFault::TrailingBytes);
    add("a second message", concat({message_, message_}), EnvelopeFault::TrailingBytes);

    // The kid.
    {
        Bytes otherKid = kid_;
        otherKid.back() ^= 0x01;
        add("an unknown kid", withProtected(canonicalProtected(otherKid)), EnvelopeFault::UnknownKid);
        add("the nil GUID", withProtected(canonicalProtected(Bytes(16, 0))), EnvelopeFault::UnknownKid);
    }

    // The signature.
    {
        Bytes payloadChanged = message_;
        payloadChanged[40] ^= 0x01;
        add("a payload byte changed", payloadChanged, EnvelopeFault::BadSignature);
        Bytes signatureChanged = message_;
        signatureChanged.back() ^= 0x01;
        add("a signature byte changed", signatureChanged, EnvelopeFault::BadSignature);
        const Bytes unsignedPart(message_.begin(), message_.end() - 66);
        add("a signature of 63 bytes", concat({unsignedPart, byteString(Bytes(message_.end() - 64, message_.end() - 1))}), EnvelopeFault::BadSignature);
        add("a signature of 65 bytes", concat({unsignedPart, byteString(concat({Bytes(message_.end() - 64, message_.end()), {0x00}}))}), EnvelopeFault::BadSignature);
        add("an empty signature", concat({unsignedPart, {0x40}}), EnvelopeFault::BadSignature);
    }
    {
        const VolatileKey deviceKey = VolatileKey::privateKey(privateScalarFromPem("keys/test-device.private.pem"), PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256));
        add("signed by another key", buildMessage(canonical(), deviceKey.id()), EnvelopeFault::BadSignature);
    }

    for (const RefusedCase& refused : cases)
    {
        SCOPED_TRACE(refused.name);
        const auto payload = read(refused.message);
        ASSERT_FALSE(payload);
        EXPECT_EQ(payload.error(), refused.fault);
    }
}

// No key in the store: every reply is refused, none is tried with another key.
TEST_F(EnvelopeReaderTest, AnEmptyStoreKnowsNoKid) {
    TestCloudKeyStore empty;
    const auto payload = EnvelopeReader(empty).read(message_);
    ASSERT_FALSE(payload);
    EXPECT_EQ(payload.error(), EnvelopeFault::UnknownKid);
}
