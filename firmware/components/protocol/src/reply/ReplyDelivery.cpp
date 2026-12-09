#include "protocol/reply/ReplyDelivery.h"

namespace ubisum::reply {

ReplyDelivery::ReplyDelivery(ReplyReader& reader, ReplyApplier& applier, IWakeSignal& loopWake)
    : reader_(reader), applier_(applier), loopWake_(loopWake)
{
}

bool ReplyDelivery::isFree() const
{
    return state_.load(std::memory_order_acquire) == State::Free;
}

bool ReplyDelivery::post(size_t length, const SentBatch& sent, std::span<const ItemSeq> batchSeqs)
{
    if (!isFree() || length > buffer_.size())
        return false;
    length_    = length;
    sent_      = sent;
    batchSeqs_ = batchSeqs;
    state_.store(State::Posted, std::memory_order_release);
    loopWake_.ring();
    return true;
}

std::optional<ReplyOutcome> ReplyDelivery::takeOutcome()
{
    if (state_.load(std::memory_order_acquire) != State::Answered)
        return std::nullopt;
    const ReplyOutcome outcome = outcome_;
    state_.store(State::Settling, std::memory_order_release);
    loopWake_.ring();
    return outcome;
}

void ReplyDelivery::step(uint64_t, ICommandIntake& commands)
{
    switch (state_.load(std::memory_order_acquire)) {
        case State::Posted:
            if (!commands.isIdle())
                return;
            outcome_   = applier_.apply(reader_.read(std::span(buffer_.data(), length_), sent_), batchSeqs_, commands);
            batchSeqs_ = {};
            state_.store(State::Answered, std::memory_order_release);
            ringSession();
            return;
        case State::Settling:
            if (!commands.isIdle())
                return;
            state_.store(State::Free, std::memory_order_release);
            ringSession();
            return;
        case State::Free:
        case State::Answered:
            return;
    }
}

void ReplyDelivery::ringSession()
{
    if (sessionBell_ != nullptr)
    {
        sessionBell_->ring();
    }
}

} // namespace ubisum::reply
