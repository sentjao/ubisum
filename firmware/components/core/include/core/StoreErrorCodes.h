#pragma once
#include <cstdint>

namespace ubisum {

// Error codes of the stores that the core writes into a fault row itself.
// They are the platform's own codes (esp_err_t on the board); the platform
// checks at compile time that each one equals its own.

// No record under the key: ESP_ERR_NVS_NOT_FOUND.
inline constexpr uint16_t kStoreRecordNotFound = 0x1102;

} // namespace ubisum
