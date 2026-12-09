#include "protocol/session/Session.h"
#include "core/session/RetryLadder.h"

namespace ubisum::session {

namespace {

constexpr const char* kTag = "session";

} // namespace

Session::Session(const ActivityDeps& activity, IOpLock& lock, const SessionDeps& deps)
    : ActivitySource(activity, lock), deps_(deps)
{
}

void Session::onServiceTimerDue(ServiceTimer)
{
    ordered_.store(true);
    deps_.bell.ring();
}

// The timer is the session's only order [K-127]: the machine's request arms
// it due now, a failure arms it at the ladder's step.
void Session::serve()
{
    if (!ordered_.exchange(false))
        return;
    runOperation(OperationKind::Session, kLimitUs, [&](OpToken t) {
        // Not due any more: a failed session's ladder re-armed it after the
        // notice (a request made during that session waits for the retry).
        if (!deps_.timers.consume(ServiceTimer::SessionRetry))
            return;
        deps_.log.info(kTag, "opened");
        run(t, deps_.clock.nowMonotonicUs() + kLimitUs);
    });
}

// Batch after batch; the first one that is not acknowledged ends the session.
void Session::run(OpToken t, uint64_t endUs)
{
    for (;;)
    {
        const std::optional<DeskAnswer> answer = ask(t, false, endUs);
        if (!answer)
        {
            endedByTime();
            return;
        }
        if (!answer->batch)
            return;
        const std::optional<reply::ReplyOutcome> outcome = exchange(t, *answer->batch, endUs);
        if (!outcome)
        {
            endedByTime();
            return;
        }
        count(*outcome);
        if (*outcome != reply::ReplyOutcome::Acknowledged)
        {
            armLadder();
            deps_.log.warn(kTag, "session ended: outcome %d, %u failed in a row", static_cast<int>(*outcome),
                           static_cast<unsigned>(deps_.counters.failedOnNetworkInARow()));
            return;
        }
        if (deps_.clock.nowMonotonicUs() + kExchangeWorstUs > endUs)
        {
            // No room for another exchange: an urgent item left opens a new
            // session at once; the rest wait. A probe the time cut short
            // cannot say there is none, so the next session opens at once too.
            const std::optional<DeskAnswer> probe = ask(t, true, endUs);
            if (!probe || probe->highPriorityLeft)
            {
                armRetry(0);
            }
            return;
        }
    }
}

// The session's time ran out, or it was cancelled, while the loop held its
// batch or its reply: a failed exchange - +1 and the ladder.
// The desks were abandoned, so the next session finds them free.
void Session::endedByTime()
{
    deps_.counters.failure();
    armLadder();
    deps_.log.warn(kTag, "session ended by its time, %u failed in a row",
                   static_cast<unsigned>(deps_.counters.failedOnNetworkInARow()));
}

void Session::armLadder()
{
    if (const auto delay = RetryLadder::delayAfter(deps_.counters.failedOnNetworkInARow()))
    {
        armRetry(*delay);
    }
}

// Nothing when the time ran out. A desk a session before this one abandoned
// is freed by the loop's next pass. A batch waits for the reply's desk too,
// since it would reuse the numbers a reply still settling borrows; a probe
// builds nothing and does not wait for it.
std::optional<DeskAnswer> Session::ask(OpToken t, bool probe, uint64_t endUs)
{
    if (!waitFor(t, endUs, [&] { return deps_.batches.isFree() && (probe || deps_.replies.isFree()); }))
        return std::nullopt;
    const bool asked = probe ? deps_.batches.requestProbe() : deps_.batches.request();
    if (!asked)
    {
        deps_.log.error(kTag, "the batch desk is busy");
        return std::nullopt;
    }
    if (!waitFor(t, endUs, [&] { return deps_.batches.isAnswered(); }))
    {
        deps_.batches.abandon();
        return std::nullopt;
    }
    return deps_.batches.take();
}

// One exchange: the transport, then the loop applies the reply. Nothing when
// the session's time ran out while the loop held the reply.
std::optional<reply::ReplyOutcome> Session::exchange(OpToken t, const BuiltBatch& batch, uint64_t endUs)
{
    if (!waitFor(t, endUs, [&] { return deps_.replies.isFree(); }))
        return std::nullopt;
    const std::optional<size_t> length = deps_.transport.exchange(t, batch.message, deps_.replies.receiveBuffer());
    if (!length)
        return reply::ReplyOutcome::Unverified;
    if (!deps_.replies.post(*length, batch.sent, batch.seqs))
        return reply::ReplyOutcome::Unverified;
    std::optional<reply::ReplyOutcome> outcome;
    if (!waitFor(t, endUs, [&] { return (outcome = deps_.replies.takeOutcome()).has_value(); }))
    {
        deps_.replies.abandon();
        return std::nullopt;
    }
    return outcome;
}

void Session::count(reply::ReplyOutcome outcome)
{
    if (reply::isSignedAnswer(outcome))
    {
        deps_.counters.signedAnswer();
        return;
    }
    deps_.counters.failure();
}

void Session::armRetry(uint64_t delayUs)
{
    deps_.timers.arm(ServiceTimer::SessionRetry, delayUs);
}

} // namespace ubisum::session
