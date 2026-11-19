#pragma once
// Host stand-in: copied from ESP-IDF 6.1, components/esp_common/include/esp_err.h.
#include <cstdint>

typedef int esp_err_t;

#define ESP_OK   0
#define ESP_FAIL -1

// Defined by the fake NVS (host/fakes/platform) for the store tests.
const char* esp_err_to_name(esp_err_t code);
