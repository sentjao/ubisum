#include "platform/NvsReadMapper.h"
#include "nvs.h"

namespace ubisum {

CrashCounterLoad::Outcome NvsReadMapper::fromRead(esp_err_t code, size_t length, size_t expected)
{
    if (code == ESP_OK && length == expected)
        return CrashCounterLoad::Outcome::Found;
    // A record of our older layout: a shorter one reads with ESP_OK, a longer
    // one does not fit the buffer, another type does not match.
    if (code == ESP_OK || code == ESP_ERR_NVS_INVALID_LENGTH || code == ESP_ERR_NVS_TYPE_MISMATCH)
        return CrashCounterLoad::Outcome::Absent;
    if (code == ESP_ERR_NVS_NOT_FOUND)
        return CrashCounterLoad::Outcome::Absent;
    return CrashCounterLoad::Outcome::Failed;
}

} // namespace ubisum
