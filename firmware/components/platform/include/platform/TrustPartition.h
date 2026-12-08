#pragma once
#include "esp_err.h"

namespace ubisum {

// The partition of what the device trusts, written at production and never by
// the firmware: the cloud's public keys. Its own partition, so that writing it
// never touches the device key and the records in the main NVS, and flashing
// an image never touches it. The partition table marks it read-only.
class TrustPartition {
public:
    static constexpr const char* kPartition = "trust";
    static constexpr const char* kNamespace = "trust";

    TrustPartition() = delete;

    // Mounts the partition, once, at the start. The result goes to the stores
    // that read it: not ESP_OK, and every read fails with it.
    static esp_err_t mount();
};

} // namespace ubisum
