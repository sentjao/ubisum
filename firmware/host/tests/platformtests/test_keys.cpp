// The device key's signer and the cloud key store: the platform's seams of the
// envelope, over PSA (TF-PSA-Crypto on the host) and the fake NVS. The device
// identity itself needs the chip's random number generator and PSA's
// persistent storage, and is checked on the board.
#include "esp_err.h"
#include "nvs.h"
#include "platform/FakeNvs.h"
#include "platform/NvsCloudKeyStore.h"
#include "platform/PsaSigner.h"
#include "platform/TrustPartition.h"
#include "protocol/envelope/EnvelopeReader.h"
#include "protocol/envelope/EnvelopeWriter.h"
#include "protocol/envelope/KidText.h"
#include "protocol/envelope/RandomKid.h"
#include "protocol/constants/ProtocolLimits.h"
#include "../protocoltests/SampleFiles.h"
#include "../protocoltests/TestKeys.h"
#include "services/FakeLog.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>

using namespace ubisum;
using namespace ubisum::envelope;
using namespace ubisum::fakes;
using namespace ubisum::tests;

namespace {

Kid toKid(const Bytes& bytes)
{
    Kid kid = {};
    std::copy_n(bytes.begin(), std::min(bytes.size(), kid.size()), kid.begin());
    return kid;
}

// ---- The kid's forms ----

TEST(KidText, TheGuidVectorBothWays)
{
    const std::string guid = readSampleText("vectors/kid-guid.json");
    const Kid         kid  = toKid(jsonHex(guid, "wire_rfc9562"));
    EXPECT_EQ(std::string(KidText::format(kid).data()), jsonString(guid, "text"));
    EXPECT_EQ(Bytes(kid.begin(), kid.end()), kidFromText(KidText::format(kid).data()));
}

TEST(KidText, EveryDigitInLowerCase)
{
    Kid kid = {};
    for (size_t i = 0; i < kid.size(); ++i)
    {
        kid[i] = static_cast<uint8_t>(0x10 * i + (15 - i));
    }
    EXPECT_EQ(std::string(KidText::format(kid).data()), "0f1e2d3c-4b5a-6978-8796-a5b4c3d2e1f0");
}

TEST(RandomKid, SetsTheVersionAndTheVariantOnly)
{
    Kid ones = {};
    ones.fill(0xFF);
    Kid zeros = {};
    const Kid fromOnes  = RandomKid::fromRandom(ones);
    const Kid fromZeros = RandomKid::fromRandom(zeros);
    for (size_t i = 0; i < ones.size(); ++i)
    {
        if (i == 6 || i == 8)
            continue;
        EXPECT_EQ(fromOnes[i], 0xFF) << i;
        EXPECT_EQ(fromZeros[i], 0x00) << i;
    }
    EXPECT_EQ(fromOnes[6], 0x4F);
    EXPECT_EQ(fromZeros[6], 0x40);
    EXPECT_EQ(fromOnes[8], 0xBF);
    EXPECT_EQ(fromZeros[8], 0x80);
    EXPECT_EQ(std::string(KidText::format(fromZeros).data()), "00000000-0000-4000-8000-000000000000");
}

// ---- PsaSigner ----

class PsaSignerTest : public ::testing::Test {
protected:
    PsaCrypto psa_;
};

// The device key's policy as on the board: the contract's batch vector, byte for byte.
TEST_F(PsaSignerTest, WritesTheBatchVectorByteForByte)
{
    const VolatileKey key = VolatileKey::privateKey(privateScalarFromPem("keys/test-device.private.pem"),
                                                    PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256));
    ASSERT_EQ(key.status(), PSA_SUCCESS);
    PsaSigner      signer(key.id());
    EnvelopeWriter writer(signer, toKid(kidFromText(readSampleText("keys/test-device.kid"))));

    const std::string vector = readSampleText("vectors/batch-envelope.json");
    const Bytes       payload = jsonHex(vector, "payload");
    std::array<uint8_t, constants::kRequestLimit> buffer = {};
    constexpr size_t kOffset = EnvelopeWriter::kMaxPrefix;
    std::copy(payload.begin(), payload.end(), buffer.begin() + kOffset);
    const auto written = writer.write(buffer, kOffset, payload.size());
    ASSERT_TRUE(written);
    EXPECT_EQ(Bytes(written->message.begin(), written->message.end()), readSampleBytes("vectors/batch-envelope.bin"));
}

TEST_F(PsaSignerTest, Rfc6979Vector)
{
    const std::string   rfc = readSampleText("vectors/rfc6979-a25.json");
    const VolatileKey   key = VolatileKey::privateKey(jsonHex(rfc, "private_key"), PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256));
    ASSERT_EQ(key.status(), PSA_SUCCESS);
    PsaSigner           signer(key.id());
    const std::string   text = jsonString(rfc, "message_ascii");
    Sha256Hash          hash = {};
    size_t              length = 0;
    ASSERT_EQ(psa_hash_compute(PSA_ALG_SHA_256, reinterpret_cast<const uint8_t*>(text.data()), text.size(),
                               hash.data(), hash.size(), &length),
              PSA_SUCCESS);
    const auto signature = signer.sign(hash);
    ASSERT_TRUE(signature);
    EXPECT_EQ(Bytes(signature->begin(), signature->end()), concat({jsonHex(rfc, "r"), jsonHex(rfc, "s")}));
}

// A key whose policy is randomized ECDSA cannot sign deterministically.
TEST_F(PsaSignerTest, ARandomizedPolicyGivesNoSignature)
{
    const VolatileKey key = VolatileKey::privateKey(privateScalarFromPem("keys/test-device.private.pem"),
                                                    PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    ASSERT_EQ(key.status(), PSA_SUCCESS);
    PsaSigner signer(key.id());
    EXPECT_FALSE(signer.sign(Sha256Hash{}));
}

TEST_F(PsaSignerTest, NoKeyGivesNoSignature)
{
    PsaSigner signer(PSA_KEY_ID_USER_MIN + 77);
    EXPECT_FALSE(signer.sign(Sha256Hash{}));
}

// ---- NvsCloudKeyStore ----

class CloudKeyStoreTest : public ::testing::Test {
protected:
    CloudKeyStoreTest() { nvs_.reset(); }

    void putRecord(const Bytes& record) { nvs_.put("cloud", record); }

    Bytes goodRecord() const { return concat({cloudKid_, cloudPoint_}); }

    bool logged(const std::string& text) const
    {
        return std::any_of(log_.lines.begin(), log_.lines.end(),
                           [&](const std::string& line) { return line.find(text) != std::string::npos; });
    }

    PsaCrypto   psa_;
    FakeNvs&    nvs_ = FakeNvs::instance();
    FakeLog     log_;
    const Bytes cloudKid_   = kidFromText(readSampleText("keys/test-cloud.kid"));
    const Bytes cloudPoint_ = publicPointFromDer("keys/test-cloud.public.der");
};

// The record found: the reply vector, signed with that key, verifies.
TEST_F(CloudKeyStoreTest, TheRecordVerifiesTheReplyVector)
{
    putRecord(goodRecord());
    NvsCloudKeyStore store(ESP_OK, log_);
    ASSERT_TRUE(store.load());
    EXPECT_EQ(nvs_.openedPartition, TrustPartition::kPartition);
    EXPECT_EQ(nvs_.openedNamespace, TrustPartition::kNamespace);
    EXPECT_TRUE(store.find(toKid(cloudKid_)));
    EXPECT_TRUE(logged(std::string("cloud key ") + KidText::format(toKid(cloudKid_)).data()));

    const Bytes message = readSampleBytes("vectors/reply-envelope.bin");
    EXPECT_TRUE(EnvelopeReader(store).read(message).has_value());
}

TEST_F(CloudKeyStoreTest, AnotherKidFindsNothing)
{
    putRecord(goodRecord());
    NvsCloudKeyStore store(ESP_OK, log_);
    ASSERT_TRUE(store.load());
    Kid other = toKid(cloudKid_);
    other[15] ^= 0x01;
    EXPECT_FALSE(store.find(other));
}

TEST_F(CloudKeyStoreTest, LoadingTwiceKeepsTheKey)
{
    putRecord(goodRecord());
    NvsCloudKeyStore store(ESP_OK, log_);
    ASSERT_TRUE(store.load());
    const auto first = store.find(toKid(cloudKid_));
    ASSERT_TRUE(store.load());
    EXPECT_EQ(store.find(toKid(cloudKid_)), first);
}

// Every way to an empty store: nothing found, the reason logged.
TEST_F(CloudKeyStoreTest, NoPartitionNoKey)
{
    putRecord(goodRecord());
    NvsCloudKeyStore store(ESP_FAIL, log_);
    EXPECT_FALSE(store.load());
    EXPECT_FALSE(store.find(toKid(cloudKid_)));
    EXPECT_TRUE(logged("E trust: cloud key unreadable"));
}

TEST_F(CloudKeyStoreTest, NoRecordNoKey)
{
    NvsCloudKeyStore store(ESP_OK, log_);
    EXPECT_FALSE(store.load());
    EXPECT_FALSE(store.find(toKid(cloudKid_)));
    EXPECT_TRUE(logged("no cloud key of 81 bytes"));
}

TEST_F(CloudKeyStoreTest, ARecordOfAnotherLengthIsNoKey)
{
    const Bytes good = goodRecord();
    for (const Bytes& record : {Bytes(good.begin(), good.end() - 1), concat({good, Bytes{0}})})
    {
        nvs_.reset();
        putRecord(record);
        NvsCloudKeyStore store(ESP_OK, log_);
        EXPECT_FALSE(store.load()) << record.size();
        EXPECT_FALSE(store.find(toKid(cloudKid_)));
    }
}

TEST_F(CloudKeyStoreTest, TheNilKidIsRefused)
{
    putRecord(concat({Bytes(16, 0), cloudPoint_}));
    NvsCloudKeyStore store(ESP_OK, log_);
    EXPECT_FALSE(store.load());
    EXPECT_FALSE(store.find(Kid{}));
    EXPECT_TRUE(logged("cloud key refused"));
}

TEST_F(CloudKeyStoreTest, ACompressedPointIsRefused)
{
    Bytes point = cloudPoint_;
    point[0]    = 0x02;
    putRecord(concat({cloudKid_, point}));
    NvsCloudKeyStore store(ESP_OK, log_);
    EXPECT_FALSE(store.load());
    EXPECT_FALSE(store.find(toKid(cloudKid_)));
}

TEST_F(CloudKeyStoreTest, APointOffTheCurveIsRefused)
{
    Bytes point = cloudPoint_;
    point[64] ^= 0x01;   // The last byte of y.
    putRecord(concat({cloudKid_, point}));
    NvsCloudKeyStore store(ESP_OK, log_);
    EXPECT_FALSE(store.load());
    EXPECT_FALSE(store.find(toKid(cloudKid_)));
    EXPECT_TRUE(logged("cloud key refused by PSA"));
}

} // namespace
