#pragma once
#include "protocol/envelope/ISigner.h"
#include <psa/crypto.h>

namespace ubisum {

// Signs with the device key, a persistent PSA key. The key's policy allows
// deterministic ECDSA only, so a randomized signature cannot be made with it.
class PsaSigner : public envelope::ISigner {
public:
    explicit PsaSigner(psa_key_id_t key) : key_(key) {}

    // Nothing when the key is missing, has another policy, or PSA fails.
    std::optional<envelope::EcdsaSignature> sign(const envelope::Sha256Hash& hash) override;

private:
    psa_key_id_t key_;
};

} // namespace ubisum
