#pragma once
#include "core/ILog.h"
#include "esp_err.h"
#include "protocol/envelope/Kid.h"
#include <psa/crypto.h>

namespace ubisum {

// Who the device is: its device_id (a random GUID, also the kid of its key)
// and its P-256 key, both created once, at the first start. The device_id is
// written last, as the identity's commit: a first start cut between the two
// steps leaves no device_id, and the next start creates both again.
// Erasing the flash makes a new device.
class DeviceIdentity {
public:
    // The device key's persistent PSA id.
    static constexpr psa_key_id_t kDeviceKeyId = PSA_KEY_ID_USER_MIN;

    DeviceIdentity(esp_err_t nvsStatus, ILog& log) : nvsStatus_(nvsStatus), log_(log) {}

    // Reads the identity, or creates it at the first start; logs the kid and
    // the public key, which an admin registers on the server. At the start,
    // before the radio is on.
    void establish();

    // false: no identity (logged); nothing can be signed.
    bool isReady() const { return ready_; }

    // The device_id; meaningful when isReady().
    const envelope::Kid& deviceId() const { return deviceId_; }

private:
    bool create();
    bool keyIsUsable() const;
    void logPublicParts() const;

    esp_err_t     nvsStatus_;
    ILog&         log_;
    envelope::Kid deviceId_ = {};
    bool          ready_    = false;
};

} // namespace ubisum
