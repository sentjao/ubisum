#include "platform/PsaSigner.h"
#include <cstddef>

namespace ubisum {

std::optional<envelope::EcdsaSignature> PsaSigner::sign(const envelope::Sha256Hash& hash)
{
    envelope::EcdsaSignature signature = {};
    size_t                   length    = 0;
    const psa_status_t status = psa_sign_hash(key_, PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256), hash.data(),
                                              hash.size(), signature.data(), signature.size(), &length);
    if (status != PSA_SUCCESS || length != signature.size())
        return std::nullopt;
    return signature;
}

} // namespace ubisum
