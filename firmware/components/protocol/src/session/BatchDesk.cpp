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

bool BatchDesk::request()
{
    if (state_.load(std::memory_order_acquire) != State::Free)
        return false;
    built_.reset();
    state_.store(State::Requested, std::memory_order_release);
    deps_.loopWake.ring();
    return true;
}

bool BatchDesk::isAnswered() const
{
    return state_.load(std::memory_order_acquire) == State::Answered;
}

std::optional<BuiltBatch> BatchDesk::take()
{
    if (!isAnswered())
        return std::nullopt;
    std::optional<BuiltBatch> answer = built_;
    state_.store(State::Free, std::memory_order_release);
    return answer;
}

void BatchDesk::step(ICommandIntake& commands)
{
    if (state_.load(std::memory_order_acquire) != State::Requested || !commands.isIdle())
        return;
    built_ = build();
    state_.store(State::Answered, std::memory_order_release);
}

std::optional<BuiltBatch> BatchDesk::build()
{
    if (!deviceId_)
    {
        deps_.log.error(kTag, "no device identity: nothing is sent");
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
    now.bootEpoch   = deps_.bootEpoch.value().value_or(0);
    now.monotonicUs = deps_.clock.nowMonotonicUs();
    now.utc         = deps_.utc.now();
    const auto payload = writer_.write(header(*batchId), items_, now);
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

batch::BatchHeader BatchDesk::header(uint32_t batchId) const
{
    batch::BatchHeader header;
    header.deviceId        = *deviceId_;
    header.bootEpoch       = deps_.bootEpoch.value().value_or(0);
    header.batchId         = batchId;
    header.lastCmdSeq      = commandSeq_ != nullptr ? commandSeq_->lastCmdSeq() : 0;
    header.replyFaultCount = deps_.replyFaults.count();
    header.lastReplyFault  = deps_.replyFaults.lastReason();
    return header;
}

} // namespace ubisum::session
