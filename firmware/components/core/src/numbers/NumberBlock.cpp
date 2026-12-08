#include "core/numbers/NumberBlock.h"

namespace ubisum {

namespace {

constexpr const char* kTag = "numbers";

} // namespace

const char* NumberBlock::name() const
{
    switch (kind_) {
        case NumberKind::SeqIssuedUpTo:
            return "seq";
        case NumberKind::BatchIdIssuedUpTo:
            return "batch_id";
        case NumberKind::BootEpoch:
            return "boot_epoch";
    }
    return "?";
}

void NumberBlock::start()
{
    if (state_.started)
        return;
    uint32_t issuedUpTo = 0;
    switch (store_.load(kind_, issuedUpTo)) {
        case LoadOutcome::Found:
        case LoadOutcome::Absent:
            state_.available  = true;
            state_.issuedUpTo = issuedUpTo;
            // The rest of the block may have been issued before the reset.
            state_.next = issuedUpTo + 1;
            break;
        case LoadOutcome::Failed:
            log_.error(kTag, "%s: unreadable, no number will be issued", name());
            state_.available = false;
            break;
    }
    state_.started = true;
}

std::optional<uint32_t> NumberBlock::take()
{
    if (!isAvailable())
        return std::nullopt;
    if (state_.next > state_.issuedUpTo)
    {
        const uint32_t upTo = state_.next + blockSize_ - 1;
        if (!store_.save(kind_, upTo))
        {
            log_.error(kTag, "%s: block up to %u not saved; a reset may repeat it", name(),
                       static_cast<unsigned>(upTo));
        }
        state_.issuedUpTo = upTo;
    }
    return state_.next++;
}

} // namespace ubisum
