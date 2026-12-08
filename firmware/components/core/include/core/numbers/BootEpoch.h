#pragma once
#include "core/ILog.h"
#include "core/ResetReason.h"
#include "core/numbers/BootEpochState.h"
#include "core/numbers/INumberStore.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// The start counter, boot_epoch: grows by 1 at every chip reset, never at a
// wake from deep sleep. Counted once per start, before anything is numbered,
// and written at once.
class BootEpoch {
public:
    BootEpoch(INumberStore& store, BootEpochState& state, ILog& log) : store_(store), state_(state), log_(log) {}

    // `reason`: the chip's own reset reason.
    void start(ResetReason reason);

    // Nothing when the store was unreadable: no batch can then be sent.
    std::optional<uint32_t> value() const;

private:
    INumberStore&   store_;
    BootEpochState& state_;
    ILog&           log_;
};

} // namespace ubisum
