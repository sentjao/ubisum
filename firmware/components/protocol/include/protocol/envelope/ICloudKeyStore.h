#pragma once
#include "core/Interface.h"
#include "protocol/envelope/Kid.h"
#include <psa/crypto.h>
#include <optional>

namespace ubisum::envelope {

// The cloud's public keys, by kid. The kid is compared exactly; no other key
// is ever tried.
class ICloudKeyStore : Interface {
public:
    virtual ~ICloudKeyStore() = default;

    // The PSA key verifying the cloud's signatures (ES256) for this kid, or
    // nothing when the kid is unknown.
    virtual std::optional<psa_key_id_t> find(const Kid& kid) const = 0;
};

} // namespace ubisum::envelope
