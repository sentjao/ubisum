#pragma once
#include "protocol/envelope/ICloudKeyStore.h"
#include <psa/crypto.h>
#include <optional>
#include <string>

namespace ubisum::hostdevice {

// A key in PSA's volatile storage, destroyed with the object.
class HostKey {
public:
    // The device's TEST private key (PKCS#8 PEM), for deterministic ECDSA only.
    static HostKey devicePrivate(const std::string& pemPath);
    // A cloud TEST public key (SubjectPublicKeyInfo DER), for verifying.
    static HostKey cloudPublic(const std::string& derPath);

    HostKey(HostKey&& other) noexcept : id_(other.id_) { other.id_ = 0; }
    HostKey(const HostKey&)            = delete;
    HostKey& operator=(const HostKey&) = delete;
    ~HostKey();

    psa_key_id_t id() const { return id_; }

private:
    explicit HostKey(psa_key_id_t id) : id_(id) {}
    psa_key_id_t id_ = 0;
};

// The one cloud key the host device trusts, by its kid.
class HostCloudKeyStore : public envelope::ICloudKeyStore {
public:
    HostCloudKeyStore(envelope::Kid kid, HostKey key) : kid_(kid), key_(std::move(key)) {}
    std::optional<psa_key_id_t> find(const envelope::Kid& kid) const override
    {
        if (kid != kid_)
            return std::nullopt;
        return key_.id();
    }

private:
    envelope::Kid kid_;
    HostKey       key_;
};

// A kid file's GUID text as its 16 bytes (RFC 9562 order).
envelope::Kid kidFromFile(const std::string& path);

} // namespace ubisum::hostdevice
