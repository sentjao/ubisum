#pragma once
#include "core/ILog.h"
#include "esp_err.h"
#include "protocol/envelope/ICloudKeyStore.h"
#include "protocol/envelope/Kid.h"
#include <psa/crypto.h>
#include <cstddef>
#include <optional>

namespace ubisum {

// The cloud's working key, read from the trust partition and imported into
// PSA once, at the start. One record, "cloud": the kid (16 bytes) and the
// public key as an uncompressed P-256 point (65 bytes). Without a usable
// record the store is empty: every reply then has an unknown kid.
class NvsCloudKeyStore : public envelope::ICloudKeyStore {
public:
    static constexpr size_t kPointLength  = 65;
    static constexpr size_t kRecordLength = sizeof(envelope::Kid) + kPointLength;

    // `trustStatus`: what mounting the trust partition gave.
    NvsCloudKeyStore(esp_err_t trustStatus, ILog& log) : trustStatus_(trustStatus), log_(log) {}
    ~NvsCloudKeyStore();

    NvsCloudKeyStore(const NvsCloudKeyStore&) = delete;
    NvsCloudKeyStore& operator=(const NvsCloudKeyStore&) = delete;

    // Reads the record and imports the key; once. false: the store stays
    // empty, and the reason is logged.
    bool load();

    std::optional<psa_key_id_t> find(const envelope::Kid& kid) const override;

private:
    esp_err_t     trustStatus_;
    ILog&         log_;
    envelope::Kid kid_ = {};
    psa_key_id_t  key_ = PSA_KEY_ID_NULL;
};

} // namespace ubisum
