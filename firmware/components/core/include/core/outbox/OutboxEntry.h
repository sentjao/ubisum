#pragma once
#include "core/Outbox.h"
#include <cstdint>
#include <type_traits>

namespace ubisum {

// One item in the outbox, with the moment it was created. The monotonic
// moment means something only inside its own boot_epoch; the UTC time, when
// it was known, means something anywhere.
struct OutboxEntry {
    OutboxItem item;
    uint32_t   createdEpoch = 0;   // 0: the epoch was unknown.
    uint64_t   createdUs    = 0;   // The monotonic clock at creation.
    bool       hasUtc       = false;
    int64_t    createdUnixS = 0;
    uint32_t   syncAgeS     = 0;
};
static_assert(std::is_trivially_copyable_v<OutboxEntry>);

} // namespace ubisum
