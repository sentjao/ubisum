#include "protocol/session/BatchDesk.h"

namespace ubisum::session {

namespace {

constexpr const char* kTag = "session";

} // namespace

BatchDesk::BatchDesk(const BatchDeskDeps& deps, std::optional<envelope::Kid> deviceId, const batch::DeviceIdentity& image)
    : deps_(deps), deviceId_(deviceId), items_(deps.outbox, deps.faults),
      envelope_(deps.signer, deviceId.value_or(envelope::Kid{}))
{
    status_.identity = image;
}

bool BatchDesk::request() { return ask(State::Requested); }

bool BatchDesk::requestProbe() { return ask(State::Probing); }

bool BatchDesk::ask(State asked)
{
    if (state_.load(std::memory_order_acquire) != State::Free)
        return false;
    answer_ = DeskAnswer{};
    state_.store(asked, std::memory_order_release);
    deps_.loopWake.ring();
    return true;
}

bool BatchDesk::isFree() const
{
    return state_.load(std::memory_order_acquire) == State::Free;
}

bool BatchDesk::isAnswered() const
{
    return state_.load(std::memory_order_acquire) == State::Answered;
}

std::optional<DeskAnswer> BatchDesk::take()
{
    if (!isAnswered())
        return std::nullopt;
    const DeskAnswer answer = answer_;
    state_.store(State::Free, std::memory_order_release);
    return answer;
}

// The session's task. The loop never touches an Answered desk, and the
// session never an Abandoned one, so each change has one writer at a time;
// the one race - the loop answering while the session gives up - is decided
// by the exchange.
void BatchDesk::abandon()
{
    State state = state_.load(std::memory_order_acquire);
    if ((state == State::Requested || state == State::Probing) &&
        state_.compare_exchange_strong(state, State::Abandoned, std::memory_order_acq_rel))
    {
        deps_.loopWake.ring();
        return;
    }
    if (state == State::Answered)
    {
        answer_ = DeskAnswer{};
        state_.store(State::Free, std::memory_order_release);
    }
}

void BatchDesk::step(ICommandIntake& commands)
{
    State state = state_.load(std::memory_order_acquire);
    if (state == State::Abandoned)
    {
        answer_ = DeskAnswer{};
        state_.store(State::Free, std::memory_order_release);
        answered();
        return;
    }
    if (state != State::Requested && state != State::Probing)
        return;
    if (state == State::Requested)
    {
        if (!commands.isIdle())
            return;
        answer_.batch = build();
    }
    answer_.highPriorityLeft = !answer_.batch && deps_.outbox.hasHighPriority();
    if (!state_.compare_exchange_strong(state, State::Answered, std::memory_order_acq_rel))
    {
        // Abandoned while it was built: the batch is dropped, its items stay.
        answer_ = DeskAnswer{};
        state_.store(State::Free, std::memory_order_release);
    }
    answered();
}

void BatchDesk::answered()
{
    if (sessionBell_ != nullptr)
    {
        sessionBell_->ring();
    }
}

std::optional<BuiltBatch> BatchDesk::build()
{
    if (!deviceId_)
    {
        deps_.log.error(kTag, "no device identity: nothing is sent");
        return std::nullopt;
    }
    // K-118: no readable boot_epoch, no batch - before a number is spent.
    const std::optional<uint32_t> bootEpoch = deps_.bootEpoch.value();
    if (!bootEpoch)
    {
        deps_.log.error(kTag, "boot_epoch unknown: nothing is sent");
        return std::nullopt;
    }
    deps_.outbox.renumberMarker();
    items_.begin(status_, status_.identity.fwVersion);
    if (items_.queued() == 0)
        return std::nullopt;
    status_.outbox.depth = static_cast<uint32_t>(items_.queued());
    const std::optional<uint32_t> batchId = deps_.batchIds.take();
    if (!batchId)
    {
        deps_.log.error(kTag, "no batch number can be issued: nothing is sent");
        return std::nullopt;
    }
    batch::Moment now;
    now.bootEpoch   = *bootEpoch;
    now.monotonicUs = deps_.clock.nowMonotonicUs();
    now.utc         = deps_.utc.now();
    const auto payload = writer_.write(header(*batchId, *bootEpoch), items_, now);
    if (!payload)
        return std::nullopt;
    const auto signedBatch = envelope_.write(writer_.requestBuffer(), batch::BatchWriter::kPayloadOffset, payload->bytes.size());
    if (!signedBatch)
    {
        deps_.log.error(kTag, "batch %u not signed: nothing is sent", static_cast<unsigned>(*batchId));
        return std::nullopt;
    }
    deps_.log.info(kTag, "batch %u: %u items, %u bytes", static_cast<unsigned>(*batchId),
                   static_cast<unsigned>(payload->itemCount), static_cast<unsigned>(signedBatch->message.size()));
    return BuiltBatch{signedBatch->message, reply::SentBatch{*deviceId_, *batchId, signedBatch->digest}, items_.takenSeqs()};
}

batch::BatchHeader BatchDesk::header(uint32_t batchId, uint32_t bootEpoch) const
{
    batch::BatchHeader header;
    header.deviceId        = *deviceId_;
    header.bootEpoch       = bootEpoch;
    header.batchId         = batchId;
    header.lastCmdSeq      = commandSeq_ != nullptr ? commandSeq_->lastCmdSeq() : 0;
    header.replyFaultCount = deps_.replyFaults.count();
    header.lastReplyFault  = deps_.replyFaults.lastReason();
    return header;
}

} // namespace ubisum::session
