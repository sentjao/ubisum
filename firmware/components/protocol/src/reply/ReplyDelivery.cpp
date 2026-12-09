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

// The session's task; the race with the loop's apply decided by the exchange.
void ReplyDelivery::abandon()
{
    State state = State::Posted;
    if (state_.compare_exchange_strong(state, State::Abandoned, std::memory_order_acq_rel))
    {
        loopWake_.ring();
        return;
    }
    if (state == State::Answered)
    {
        state_.store(State::Settling, std::memory_order_release);
        loopWake_.ring();
    }
}

void ReplyDelivery::step(uint64_t, ICommandIntake& commands)
{
    State state = state_.load(std::memory_order_acquire);
    switch (state) {
        case State::Posted:
            if (!commands.isIdle())
                return;
            outcome_   = applier_.apply(reader_.read(std::span(buffer_.data(), length_), sent_), batchSeqs_, commands);
            batchSeqs_ = {};
            // Abandoned while applied: the commands may hold the buffer, so it
            // settles before it is free.
            if (!state_.compare_exchange_strong(state, State::Answered, std::memory_order_acq_rel))
            {
                state_.store(State::Settling, std::memory_order_release);
            }
            ringSession();
            return;
        case State::Abandoned:
            batchSeqs_ = {};
            state_.store(State::Free, std::memory_order_release);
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
