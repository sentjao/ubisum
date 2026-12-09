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
    retryDue_.store(true);
    deps_.bell.ring();
}

void Session::serve()
{
    const bool asked = deps_.outbox.takeSessionRequest();
    const bool retry = retryDue_.exchange(false);
    if (!asked && !retry)
        return;
    deps_.log.info(kTag, "session: %s", asked ? "requested" : "retry");
    runOperation(OperationKind::Session, kLimitUs, [&](OpToken t) {
        // A session for any cause takes the retry's place.
        if (!deps_.timers.consume(ServiceTimer::SessionRetry))
        {
            deps_.timers.cancel(ServiceTimer::SessionRetry);
        }
        run(t, deps_.clock.nowMonotonicUs() + kLimitUs);
    });
    // A request made during the session was served by it, or waits for the
    // retry with the rest.
    deps_.outbox.takeSessionRequest();
}

// Batch after batch; the first one that is not acknowledged ends the session.
void Session::run(OpToken t, uint64_t endUs)
{
    for (;;)
    {
        const std::optional<DeskAnswer> answer = ask(t, false, endUs);
        if (!answer || !answer->batch)
            return;
        const std::optional<reply::ReplyOutcome> outcome = exchange(t, *answer->batch, endUs);
        if (!outcome)
            return;
        count(*outcome);
        if (*outcome != reply::ReplyOutcome::Acknowledged)
        {
            const auto delay = RetryLadder::delayAfter(deps_.counters.failedOnNetworkInARow());
            if (delay)
            {
                armRetry(*delay);
            }
            deps_.log.warn(kTag, "session ended: outcome %d, %u failed in a row", static_cast<int>(*outcome),
                           static_cast<unsigned>(deps_.counters.failedOnNetworkInARow()));
            return;
        }
        if (deps_.clock.nowMonotonicUs() + kExchangeWorstUs > endUs)
        {
            // No room for another exchange: an urgent item left opens a new
            // session at once; the rest wait.
            const std::optional<DeskAnswer> probe = ask(t, true, endUs);
            if (probe && probe->highPriorityLeft)
            {
                armRetry(0);
            }
            return;
        }
    }
}

std::optional<DeskAnswer> Session::ask(OpToken t, bool probe, uint64_t endUs)
{
    const bool asked = probe ? deps_.batches.requestProbe() : deps_.batches.request();
    if (!asked)
    {
        deps_.log.error(kTag, "the batch desk is busy");
        return std::nullopt;
    }
    if (!waitFor(t, endUs, [&] { return deps_.batches.isAnswered(); }))
        return std::nullopt;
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
        return std::nullopt;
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
