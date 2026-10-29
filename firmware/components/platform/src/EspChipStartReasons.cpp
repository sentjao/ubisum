#include "platform/EspChipStartReasons.h"
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "platform/ResetReasonMapper.h"
#include "platform/WakeReasonMapper.h"
#include <algorithm>

namespace ubisum {

ResetReason EspChipStartReasons::resetReason() const
{
    return ResetReasonMapper::fromChip(esp_reset_reason());
}

uint32_t EspChipStartReasons::wakeReasons() const
{
    // No pin wakes the chip yet: the sensor, the loops and the PMU come with
    // their drivers, and so do their entries in this table.
    return WakeReasonMapper::fromChip(esp_sleep_get_wakeup_causes(), esp_sleep_get_ext1_wakeup_status(), {});
}

bool EspChipStartReasons::imagePendingVerify() const
{
    const esp_partition_t* running = esp_ota_get_running_partition();
    if (running == nullptr)
        return false;
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    if (esp_ota_get_state_partition(running, &state) != ESP_OK)
        return false;
    return state == ESP_OTA_IMG_PENDING_VERIFY;
}

ImageFingerprint EspChipStartReasons::imageFingerprint() const
{
    const esp_app_desc_t* app = esp_app_get_description();
    ImageFingerprint f = {};
    std::copy_n(app->app_elf_sha256, f.size(), f.begin());
    return f;
}

} // namespace ubisum
