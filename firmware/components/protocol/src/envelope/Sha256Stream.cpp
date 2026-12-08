#include "protocol/envelope/Sha256Stream.h"

namespace ubisum::envelope {

Sha256Stream::Sha256Stream()
    : operation_(psa_hash_operation_init())
{
    failed_ = psa_hash_setup(&operation_, PSA_ALG_SHA_256) != PSA_SUCCESS;
}

Sha256Stream::~Sha256Stream()
{
    psa_hash_abort(&operation_);
}

void Sha256Stream::update(std::span<const uint8_t> bytes)
{
    if (failed_)
        return;
    failed_ = psa_hash_update(&operation_, bytes.data(), bytes.size()) != PSA_SUCCESS;
}

std::optional<Sha256Hash> Sha256Stream::finish()
{
    if (failed_)
        return std::nullopt;
    failed_ = true;  // A stream finishes once.
    Sha256Hash hash  = {};
    size_t     length = 0;
    if (psa_hash_finish(&operation_, hash.data(), hash.size(), &length) != PSA_SUCCESS || length != hash.size())
        return std::nullopt;
    return hash;
}

} // namespace ubisum::envelope
