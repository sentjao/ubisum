#include "platform/NvsCloudKeyStore.h"
#include "NvsRecordIo.h"
#include "platform/TrustPartition.h"
#include "protocol/envelope/KidText.h"
#include <algorithm>
#include <array>
#include <cstdint>

namespace ubisum {

namespace {

constexpr const char* kTag       = "trust";
constexpr const char* kCloudKey  = "cloud";
constexpr uint8_t     kUncompressed = 0x04;

using CloudKeyRecord = std::array<uint8_t, NvsCloudKeyStore::kRecordLength>;

bool isNil(const envelope::Kid& kid)
{
    return std::all_of(kid.begin(), kid.end(), [](uint8_t b) { return b == 0; });
}

} // namespace

NvsCloudKeyStore::~NvsCloudKeyStore()
{
    if (key_ != PSA_KEY_ID_NULL)
    {
        psa_destroy_key(key_);
    }
}

bool NvsCloudKeyStore::load()
{
    if (key_ != PSA_KEY_ID_NULL)
        return true;

    CloudKeyRecord record = {};
    esp_err_t      code   = ESP_OK;
    const NvsPlace place{TrustPartition::kPartition, TrustPartition::kNamespace};
    switch (readRecord(trustStatus_, kCloudKey, record, code, log_, place)) {
        case LoadOutcome::Found:
            break;
        case LoadOutcome::Absent:
            log_.warn(kTag, "no cloud key of %u bytes: every reply will be refused",
                      static_cast<unsigned>(kRecordLength));
            return false;
        case LoadOutcome::Failed:
            log_.error(kTag, "cloud key unreadable (%s): every reply will be refused", esp_err_to_name(code));
            return false;
    }

    envelope::Kid kid = {};
    std::copy_n(record.begin(), kid.size(), kid.begin());
    const uint8_t* point = record.data() + kid.size();
    if (isNil(kid) || point[0] != kUncompressed)
    {
        log_.error(kTag, "cloud key refused: a nil kid or not an uncompressed point");
        return false;
    }

    // PSA checks that the point lies on the curve.
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes, PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attributes, 256);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_VERIFY_HASH);
    psa_set_key_algorithm(&attributes, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    psa_key_id_t       key    = PSA_KEY_ID_NULL;
    const psa_status_t status = psa_import_key(&attributes, point, kPointLength, &key);
    if (status != PSA_SUCCESS)
    {
        log_.error(kTag, "cloud key refused by PSA (%d)", static_cast<int>(status));
        return false;
    }

    kid_ = kid;
    key_ = key;
    log_.info(kTag, "cloud key %s", envelope::KidText::format(kid_).data());
    return true;
}

std::optional<psa_key_id_t> NvsCloudKeyStore::find(const envelope::Kid& kid) const
{
    if (key_ == PSA_KEY_ID_NULL || kid != kid_)
        return std::nullopt;
    return key_;
}

} // namespace ubisum
