// The protocol's third-party code, linked into the host build: each test proves
// one link of the chain works on the PC. The envelope's own tests, over the
// contract's vectors, replace these when the envelope is written.
#include "version_probe.pb.h"
#include <pb_decode.h>
#include <pb_encode.h>
#include <psa/crypto.h>
#include <t_cose/t_cose_sign1_sign.h>
#include <t_cose/t_cose_sign1_verify.h>
#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <cstring>

namespace {

// A P-256 key pair in PSA's volatile storage, destroyed with the object.
class VolatileP256Key {
public:
    explicit VolatileP256Key(psa_algorithm_t algorithm)
    {
        psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
        psa_set_key_type(&attributes, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
        psa_set_key_bits(&attributes, 256);
        psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_SIGN_HASH | PSA_KEY_USAGE_VERIFY_HASH);
        psa_set_key_algorithm(&attributes, algorithm);
        status_ = psa_generate_key(&attributes, &id_);
    }

    ~VolatileP256Key()
    {
        psa_destroy_key(id_);
    }

    VolatileP256Key(const VolatileP256Key&) = delete;
    VolatileP256Key& operator=(const VolatileP256Key&) = delete;

    psa_status_t status() const { return status_; }
    psa_key_id_t id() const { return id_; }

private:
    psa_key_id_t id_ = PSA_KEY_ID_NULL;
    psa_status_t status_ = PSA_ERROR_GENERIC_ERROR;
};

class ProtocolPlumbing : public ::testing::Test {
protected:
    void SetUp() override
    {
        ASSERT_EQ(psa_crypto_init(), PSA_SUCCESS);
    }
};

} // namespace

// nanopb's runtime and the generated code: a VersionProbe survives a round trip.
TEST_F(ProtocolPlumbing, NanopbRoundTrip) {
    ubisum_device_protocol_VersionProbe written = ubisum_device_protocol_VersionProbe_init_zero;
    written.has_v = true;
    written.v = 1;
    std::array<uint8_t, ubisum_device_protocol_VersionProbe_size> buffer{};
    pb_ostream_t output = pb_ostream_from_buffer(buffer.data(), buffer.size());
    ASSERT_TRUE(pb_encode(&output, ubisum_device_protocol_VersionProbe_fields, &written)) << PB_GET_ERROR(&output);

    ubisum_device_protocol_VersionProbe read = ubisum_device_protocol_VersionProbe_init_zero;
    pb_istream_t input = pb_istream_from_buffer(buffer.data(), output.bytes_written);
    ASSERT_TRUE(pb_decode(&input, ubisum_device_protocol_VersionProbe_fields, &read)) << PB_GET_ERROR(&input);
    EXPECT_TRUE(read.has_v);
    EXPECT_EQ(read.v, 1u);
}

// PSA Crypto: the device's signature is deterministic, so the same hash signed
// twice gives the same bytes, and the signature verifies.
TEST_F(ProtocolPlumbing, PsaDeterministicEcdsa) {
    const psa_algorithm_t algorithm = PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256);
    VolatileP256Key key(algorithm);
    ASSERT_EQ(key.status(), PSA_SUCCESS);

    std::array<uint8_t, 32> hash{};
    hash.fill(0x5A);
    std::array<uint8_t, 64> first{};
    std::array<uint8_t, 64> second{};
    size_t firstLength = 0;
    size_t secondLength = 0;
    ASSERT_EQ(psa_sign_hash(key.id(), algorithm, hash.data(), hash.size(), first.data(), first.size(), &firstLength), PSA_SUCCESS);
    ASSERT_EQ(psa_sign_hash(key.id(), algorithm, hash.data(), hash.size(), second.data(), second.size(), &secondLength), PSA_SUCCESS);

    ASSERT_EQ(firstLength, 64u);
    ASSERT_EQ(secondLength, 64u);
    EXPECT_EQ(first, second);
    EXPECT_EQ(psa_verify_hash(key.id(), algorithm, hash.data(), hash.size(), first.data(), firstLength), PSA_SUCCESS);
}

// t_cose and QCBOR over PSA: a COSE_Sign1 signed with ES256 verifies and gives
// back its payload.
TEST_F(ProtocolPlumbing, TcoseSign1RoundTrip) {
    VolatileP256Key key(PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    ASSERT_EQ(key.status(), PSA_SUCCESS);
    struct t_cose_key coseKey = T_COSE_NULL_KEY;
    coseKey.crypto_lib = T_COSE_CRYPTO_LIB_PSA;
    coseKey.k.key_handle = key.id();

    static const uint8_t kPayload[] = {0x08, 0x01};
    const struct q_useful_buf_c payload = {kPayload, sizeof(kPayload)};

    struct t_cose_sign1_sign_ctx signer;
    t_cose_sign1_sign_init(&signer, 0, T_COSE_ALGORITHM_ES256);
    t_cose_sign1_set_signing_key(&signer, coseKey, NULL_Q_USEFUL_BUF_C);
    std::array<uint8_t, 256> buffer{};
    const struct q_useful_buf output = {buffer.data(), buffer.size()};
    struct q_useful_buf_c signedMessage = NULL_Q_USEFUL_BUF_C;
    ASSERT_EQ(t_cose_sign1_sign(&signer, payload, output, &signedMessage), T_COSE_SUCCESS);

    struct t_cose_sign1_verify_ctx verifier;
    t_cose_sign1_verify_init(&verifier, 0);
    t_cose_sign1_set_verification_key(&verifier, coseKey);
    struct q_useful_buf_c verifiedPayload = NULL_Q_USEFUL_BUF_C;
    ASSERT_EQ(t_cose_sign1_verify(&verifier, signedMessage, &verifiedPayload, nullptr), T_COSE_SUCCESS);

    ASSERT_EQ(verifiedPayload.len, sizeof(kPayload));
    EXPECT_EQ(std::memcmp(verifiedPayload.ptr, kPayload, sizeof(kPayload)), 0);
}
