#include "core/numbers/BootEpoch.h"

namespace ubisum {

namespace {

constexpr const char* kTag = "numbers";

} // namespace

void BootEpoch::start(ResetReason reason)
{
    const bool chipReset = isChipReset(reason);
    if (state_.known && !chipReset)
        return;
    uint32_t stored = 0;
    switch (store_.load(NumberKind::BootEpoch, stored)) {
        case LoadOutcome::Found:
        case LoadOutcome::Absent:
            break;
        case LoadOutcome::Failed:
            log_.error(kTag, "boot_epoch: unreadable, no batch will be sent");
            state_.known = false;
            return;
    }
    // A wake whose state was lost cannot happen on the board: the state lives
    // as long as the RTC memory. It is read, not counted.
    state_.value = chipReset ? stored + 1 : stored;
    state_.known = true;
    if (chipReset && !store_.save(NumberKind::BootEpoch, state_.value))
    {
        log_.error(kTag, "boot_epoch %u not saved; the next reset may repeat it", static_cast<unsigned>(state_.value));
    }
}

std::optional<uint32_t> BootEpoch::value() const
{
    if (!state_.known)
        return std::nullopt;
    return state_.value;
}

} // namespace ubisum
