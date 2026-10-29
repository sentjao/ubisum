#pragma once
#include "core/ResetReason.h"
#include "esp_system.h"

namespace ubisum {

// Why the chip reset, in the core's terms: one value of ESP-IDF to one of the
// core, without rules. The rules (the forced-sleep mark, the OTA reboot) are
// the core's StartFactsReader.
class ResetReasonMapper {
public:
    ResetReasonMapper() = delete;

    // Every value of esp_reset_reason_t is named: a value a newer ESP-IDF adds
    // does not compile until it is placed. A number outside the enum is Other.
    static ResetReason fromChip(esp_reset_reason_t reason);
};

} // namespace ubisum
