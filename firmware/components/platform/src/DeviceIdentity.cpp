#include "platform/DeviceIdentity.h"
#include "NvsRecordIo.h"
#include "bootloader_random.h"
#include "esp_random.h"
#include "protocol/envelope/KidText.h"
#include "protocol/envelope/RandomKid.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace ubisum {

namespace {

constexpr const char* kTag         = "identity";
constexpr const char* kDeviceIdKey = "device_id";
constexpr size_t      kPointLength = 65;

psa_key_attributes_t deviceKeyAttributes()
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_id(&attributes, DeviceIdentity::kDeviceKeyId);
    psa_set_key_lifetime(&attributes, PSA_KEY_LIFETIME_PERSISTENT);
    psa_set_key_type(&attributes, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attributes, 256);
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_SIGN_HASH);
    psa_set_key_algorithm(&attributes, PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256));
    return attributes;
}

// The radio is off at the start, so the chip's random number generator has
// no true entropy source of its own: one is switched on for the scope.
class TrueEntropy {
public:
    TrueEntropy() { bootloader_random_enable(); }
    ~TrueEntropy() { bootloader_random_disable(); }
    TrueEntropy(const TrueEntropy&) = delete;
    TrueEntropy& operator=(const TrueEntropy&) = delete;
};

} // namespace

void DeviceIdentity::establish()
{
    esp_err_t code = ESP_OK;
    switch (readRecord(nvsStatus_, kDeviceIdKey, deviceId_, code, log_)) {
        case LoadOutcome::Found:
            ready_ = keyIsUsable();
            if (!ready_)
            {
                log_.error(kTag, "device_id without a usable device key: nothing will be signed; "
                                 "erasing the flash makes a new device");
            }
            break;
        case LoadOutcome::Absent:
            ready_ = create();
            break;
        case LoadOutcome::Failed:
            // Never created again on a read that failed: that would be a new device.
            log_.error(kTag, "device_id unreadable (%s): nothing will be signed", esp_err_to_name(code));
            ready_ = false;
            break;
    }
    if (ready_)
    {
        logPublicParts();
    }
}

bool DeviceIdentity::create()
{
    log_.info(kTag, "first start: creating the device identity");
    envelope::Kid random = {};
    psa_status_t  status = PSA_SUCCESS;
    {
        const TrueEntropy entropy;
        esp_fill_random(random.data(), random.size());
        // A key left by a first start cut before its device_id was written.
        psa_destroy_key(kDeviceKeyId);
        const psa_key_attributes_t attributes = deviceKeyAttributes();
        psa_key_id_t               created    = PSA_KEY_ID_NULL;
        status = psa_generate_key(&attributes, &created);
    }
    if (status != PSA_SUCCESS)
    {
        log_.error(kTag, "device key not generated (%d): nothing will be signed", static_cast<int>(status));
        return false;
    }
    deviceId_ = envelope::RandomKid::fromRandom(random);
    const esp_err_t err = writeRecord(nvsStatus_, kDeviceIdKey, deviceId_);
    if (err != ESP_OK)
    {
        log_.error(kTag, "device_id not written (%s): the next start creates the identity again",
                   esp_err_to_name(err));
        return false;
    }
    return true;
}

bool DeviceIdentity::keyIsUsable() const
{
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    if (psa_get_key_attributes(kDeviceKeyId, &attributes) != PSA_SUCCESS)
        return false;
    const bool usable = psa_get_key_type(&attributes) == PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1)
                        && psa_get_key_bits(&attributes) == 256
                        && psa_get_key_algorithm(&attributes) == PSA_ALG_DETERMINISTIC_ECDSA(PSA_ALG_SHA_256)
                        && (psa_get_key_usage_flags(&attributes) & PSA_KEY_USAGE_SIGN_HASH) != 0;
    psa_reset_key_attributes(&attributes);
    return usable;
}

void DeviceIdentity::logPublicParts() const
{
    log_.info(kTag, "kid %s", envelope::KidText::format(deviceId_).data());
    std::array<uint8_t, kPointLength> point  = {};
    size_t                            length = 0;
    if (psa_export_public_key(kDeviceKeyId, point.data(), point.size(), &length) != PSA_SUCCESS
        || length != point.size())
    {
        log_.error(kTag, "public key not exported");
        return;
    }
    constexpr const char*                 kDigits = "0123456789abcdef";
    std::array<char, 2 * kPointLength + 1> hex     = {};
    for (size_t i = 0; i < point.size(); ++i)
    {
        hex[2 * i]     = kDigits[point[i] >> 4];
        hex[2 * i + 1] = kDigits[point[i] & 0x0F];
    }
    log_.info(kTag, "public key (P-256, uncompressed, hex) %s", hex.data());
}

} // namespace ubisum
