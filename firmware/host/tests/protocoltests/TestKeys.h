#pragma once
// The test keys in PSA's volatile storage, and the envelope's seams over
// them: a deterministic signer with a device key, and a cloud key store.
#include "SampleFiles.h"
#include "protocol/envelope/ICloudKeyStore.h"
#include "protocol/envelope/ISigner.h"
#include <psa/crypto.h>
#include <algorithm>
#include <map>
#include <optional>
#include <utility>

namespace ubisum::tests {

// PSA Crypto initialised: the first member of a fixture whose members hold keys.
struct PsaCrypto {
    PsaCrypto() { EXPECT_EQ(psa_crypto_init(), PSA_SUCCESS); }
};

// A P-256 key imported into PSA, destroyed with the object.
class VolatileKey {
public:
    // A private key, for signing with this algorithm.
    static VolatileKey privateKey(const Bytes& scalar, psa_algorithm_t algorithm)
    {
        return VolatileKey(PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1), PSA_KEY_USAGE_SIGN_HASH | PSA_KEY_USAGE_VERIFY_HASH, algorithm, scalar);
    }

    // A public key, for verifying ES256 (the policy the stock t_cose adapter asks for).
    static VolatileKey publicKey(const Bytes& point)
    {
        return VolatileKey(PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1), PSA_KEY_USAGE_VERIFY_HASH, PSA_ALG_ECDSA(PSA_ALG_SHA_256), point);
    }

    VolatileKey(VolatileKey&& other) noexcept
        : id_(std::exchange(other.id_, PSA_KEY_ID_NULL))
        , status_(other.status_)
    {
    }

    ~VolatileKey()
    {
        if (id_ != PSA_KEY_ID_NULL)
            psa_destroy_key(id_);
    }

    VolatileKey(const VolatileKey&) = delete;
    VolatileKey& operator=(const VolatileKey&) = delete;
    VolatileKey& operator=(VolatileKey&&) = delete;

    psa_status_t status() const { return status_; }
    psa_key_id_t id() const { return id_; }

private:
    VolatileKey(psa_key_type_t type, psa_key_usage_t usage, psa_algorithm_t algorithm, const Bytes& material)
    {
        psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
        psa_set_key_type(&attributes, type);
        psa_set_key_bits(&attributes, 256);
        psa_set_key_usage_flags(&attributes, usage);
        psa_set_key_algorithm(&attributes, algorithm);
        status_ = psa_import_key(&attributes, material.data(), material.size(), &id_);
    }

    psa_key_id_t id_     = PSA_KEY_ID_NULL;
    psa_status_t status_ = PSA_ERROR_GENERIC_ERROR;
};

// Signs as the device does: deterministic ECDSA, the policy itself refusing a
// randomized signature.
class TestSigner : public envelope::ISigner {
public:
    explicit TestSigner(const Bytes& scalar)
        : key_(VolatileKey::privateKey(scalar, PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256)))
    {
    }

    psa_status_t status() const { return key_.status(); }

    std::optional<envelope::EcdsaSignature> sign(const envelope::Sha256Hash& hash) override
    {
        envelope::EcdsaSignature signature = {};
        size_t                   length    = 0;
        if (psa_sign_hash(key_.id(), PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256), hash.data(), hash.size(),
                          signature.data(), signature.size(), &length) != PSA_SUCCESS || length != signature.size())
            return std::nullopt;
        return signature;
    }

private:
    VolatileKey key_;
};

// The cloud keys by kid.
class TestCloudKeyStore : public envelope::ICloudKeyStore {
public:
    psa_status_t add(const Bytes& kid, const Bytes& point)
    {
        envelope::Kid key = {};
        std::copy_n(kid.begin(), std::min(kid.size(), key.size()), key.begin());
        auto [entry, added] = keys_.emplace(key, VolatileKey::publicKey(point));
        return entry->second.status();
    }

    std::optional<psa_key_id_t> find(const envelope::Kid& kid) const override
    {
        const auto entry = keys_.find(kid);
        if (entry == keys_.end())
            return std::nullopt;
        return entry->second.id();
    }

private:
    std::map<envelope::Kid, VolatileKey> keys_;
};

} // namespace ubisum::tests
