#include "KeyStore.h"

#include "esp_mac.h"
#include "nvs.h"

namespace phonekey::KeyStore {

namespace {

constexpr const char* kNamespace = "phonekey";
constexpr const char* kKeySecret = "secret";

bool loadBlob(const char* key, uint8_t* out, size_t len) {
    nvs_handle_t h;
    if (nvs_open(kNamespace, NVS_READONLY, &h) != ESP_OK) return false;
    size_t size = len;
    esp_err_t err = nvs_get_blob(h, key, out, &size);
    nvs_close(h);
    return err == ESP_OK && size == len;
}

bool saveBlob(const char* key, const uint8_t* data, size_t len) {
    nvs_handle_t h;
    if (nvs_open(kNamespace, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, key, data, len);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

} // namespace

bool init() {
    // NVS itself is initialized in app_main (NimBLE needs it too).
    return true;
}

bool loadSecret(uint8_t out[kSecretLen]) { return loadBlob(kKeySecret, out, kSecretLen); }

bool saveSecret(const uint8_t secret[kSecretLen]) { return saveBlob(kKeySecret, secret, kSecretLen); }

void trackerId(uint8_t out[kTrackerIdLen]) {
    esp_efuse_mac_get_default(out);
}

} // namespace phonekey::KeyStore
