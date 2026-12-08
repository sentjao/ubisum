#include "protocol/reply/ReplyApplier.h"

namespace ubisum::reply {

namespace {

constexpr const char* kTag = "reply";

} // namespace

ReplyApplier::ReplyApplier(IUtcClock& clock, IOutboxQueue& outbox, IFaultBacklog& faults, ReplyFaultCounter& counter, ILog& log)
    : clock_(clock), outbox_(outbox), faults_(faults), counter_(counter), log_(log)
{
}

ReplyOutcome ReplyApplier::apply(const std::expected<SoundReply, RefusedReply>& verdict, std::span<const ItemSeq> batchSeqs,
                                 ICommandIntake& intake)
{
    if (!verdict)
        return refused(verdict.error());
    if (verdict->kind == ReplyKind::Refusal)
        return refusal(*verdict);
    return acknowledgement(*verdict, batchSeqs, intake);
}

// Nothing of a refused reply applies. Class 1's origin is unknown: it is not
// counted.
ReplyOutcome ReplyApplier::refused(const RefusedReply& reply)
{
    switch (reply.replyClass) {
        case ReplyClass::Unverified:
            log_.warn(kTag, "unverified reply, envelope fault %d",
                      reply.envelopeFault ? static_cast<int>(*reply.envelopeFault) : -1);
            return ReplyOutcome::Unverified;
        case ReplyClass::NotThisBatch:
            log_.warn(kTag, "signed reply about another batch, reason %d", static_cast<int>(reply.reason.value_or(Reason{})));
            countRefused(reply);
            return ReplyOutcome::NotThisBatch;
        case ReplyClass::BreaksContract:
            log_.error(kTag, "signed reply breaking the contract, reason %d", static_cast<int>(reply.reason.value_or(Reason{})));
            countRefused(reply);
            return ReplyOutcome::BreaksContract;
    }
    return ReplyOutcome::Unverified;
}

// A signed refusal: the clock only; fault_ack and commands are ignored.
ReplyOutcome ReplyApplier::refusal(const SoundReply& reply)
{
    log_.warn(kTag, "batch refused, reason %d", static_cast<int>(reply.refusalReason));
    count(setClock(reply));
    return ReplyOutcome::BatchRefused;
}

ReplyOutcome ReplyApplier::acknowledgement(const SoundReply& reply, std::span<const ItemSeq> batchSeqs, ICommandIntake& intake)
{
    std::optional<Reason> fault = setClock(reply);
    outbox_.acknowledge(batchSeqs);
    if (const auto faultAck = acknowledgeFaults(reply))
        fault = faultAck;
    if (const auto numbers = commands_.load(reply.commands, reply.payload))
        fault = numbers;
    count(fault);
    log_.info(kTag, "batch acknowledged: %u items, %u commands", static_cast<unsigned>(batchSeqs.size()),
              static_cast<unsigned>(commands_.count()));
    intake.begin(commands_);
    return ReplyOutcome::Acknowledged;
}

std::optional<ReplyApplier::Reason> ReplyApplier::setClock(const SoundReply& reply)
{
    if (reply.serverTimeInvalid())
        return ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_SERVER_TIME_INVALID;
    clock_.setFromServer(*reply.serverTimeUnixS);
    return std::nullopt;
}

std::optional<ReplyApplier::Reason> ReplyApplier::acknowledgeFaults(const SoundReply& reply)
{
    if (reply.faultAckInvalid())
        return ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_FAULT_ACK_INVALID;
    if (reply.faultAckState == FaultAckDecoder::State::Sound)
        faults_.markReported(reply.faultAck->record_id, std::span(reply.faultAck->fault_ids, reply.faultAck->fault_ids_count));
    return std::nullopt;
}

// Class 2 and 3 always carry their reason.
void ReplyApplier::countRefused(const RefusedReply& reply)
{
    if (reply.reason)
        counter_.record(*reply.reason);
}

void ReplyApplier::count(std::optional<Reason> fault)
{
    if (!fault)
    {
        counter_.reset();
        return;
    }
    log_.warn(kTag, "faulty signed reply, reason %d", static_cast<int>(*fault));
    counter_.record(*fault);
}

} // namespace ubisum::reply
