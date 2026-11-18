#pragma once
#include "core/ResetReason.h"
#include "core/loop/StartFacts.h"
#include <cstdint>
#include <type_traits>

namespace ubisum {

// The crash counter, kept in flash (NVS): it must survive a power loss.
// formatMagic is the version of this layout: a record with another magic is
// read as if there were none. ownerImage: the image the count belongs to.
struct CrashGuardData {
    uint16_t         formatMagic    = 0;
    uint8_t          faultsInRow    = 0;
    ResetReason      lastReasons[3] = {ResetReason::PowerOn, ResetReason::PowerOn, ResetReason::PowerOn};
    ImageFingerprint ownerImage     = {};

    friend bool operator==(const CrashGuardData&, const CrashGuardData&) = default;
};
static_assert(std::is_trivially_copyable_v<CrashGuardData>);
static_assert(sizeof(CrashGuardData) == 14, "CrashGuardData layout changed: change CrashGuard::kFormatMagic too");

} // namespace ubisum
