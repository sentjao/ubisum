#pragma once
#include <cstddef>
#include <cstdint>

namespace phonekey {

// Secrets of the prototype, kept in NVS. Entered by hand (HLD 15.1, POC).
namespace KeyStore {

constexpr size_t kSecretLen    = 32;  // HMAC-SHA256 key shared with the phone
constexpr size_t kTrackerIdLen = 6;   // factory base MAC

bool init();

bool loadSecret(uint8_t out[kSecretLen]);
bool saveSecret(const uint8_t secret[kSecretLen]);

// trackerId in "HMAC(phoneKey, nonce || trackerId)".
void trackerId(uint8_t out[kTrackerIdLen]);

} // namespace KeyStore
} // namespace phonekey
