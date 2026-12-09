#pragma once
#include "core/Config.h"
#include "core/IClock.h"
#include "core/ILog.h"
#include "core/loop/ActivitySource.h"
#include "core/loop/ILock.h"
#include "core/loop/IServiceTimers.h"
#include "core/loop/IWakeSignal.h"
#include "core/session/SessionCounters.h"
#include "protocol/constants/ProtocolLimits.h"
#include "protocol/reply/ReplyDelivery.h"
#include "protocol/reply/ReplyOutcome.h"
#include "protocol/session/BatchDesk.h"
#include "protocol/session/ITransport.h"
#include <atomic>
#include <cstdint>
#include <optional>

namespace ubisum::session {

struct SessionDeps {
    BatchDesk&            batches;
    reply::ReplyDelivery& replies;
    ITransport&           transport;
    SessionCounters&      counters;
    IServiceTimers&       timers;
    IWakeSignal&          bell;    // The session's own task: rung by the desks and its timer.
    const IClock&         clock;
    ILog&                 log;
};

// The sending side: one session at a time on its own task, as the operation
// Session. It opens when its timer is due - armed due now by the machine's
// request, or at the ladder's step by a failure [K-127] - sends batch after
// batch while the outbox holds items and an exchange fits before the limit,
// and ends at the first failure. The
// loop builds each batch and applies each reply; this task only exchanges
// bytes and counts the failures in a row. A failure arms the retry at the
// ladder's step; a signed answer arms none.
class Session : public ActivitySource, public IServiceTimerSink {
public:
    static constexpr uint64_t kLimitUs = minutesToUs(2);
    // The worst case of one exchange: the reply time-out and a margin for the
    // connection, TLS and the send, to be measured with the modem.
    static constexpr uint64_t kExchangeWorstUs = secondsToUs(constants::kReplyTimeoutS + 10);

    Session(const ActivityDeps& activity, IOpLock& lock, const SessionDeps& deps);

    // The loop task: the timer is due. Sets the order and rings the task.
    void onServiceTimerDue(ServiceTimer t) override;

    // The session's task: runs a session if one was ordered since the last
    // call; returns at once if none was.
    void serve();

protected:
    void onStart(const ServiceStart&) override {}
    void onOperationTimeout(OpToken, OperationKind) override { deps_.bell.ring(); }
    void onCancelPendingOrder() override { ordered_.store(false); }

private:
    void                               run(OpToken t, uint64_t endUs);
    std::optional<DeskAnswer>          ask(OpToken t, bool probe, uint64_t endUs);
    std::optional<reply::ReplyOutcome> exchange(OpToken t, const BuiltBatch& batch, uint64_t endUs);
    void                               count(reply::ReplyOutcome outcome);
    void                               armRetry(uint64_t delayUs);
    void                               armLadder();
    void                               endedByTime();

    // Waits on the bell until `ready()` holds; false at the limit or a cancel.
    template <class Ready>
    bool waitFor(OpToken t, uint64_t endUs, Ready&& ready)
    {
        while (!ready())
        {
            if (cancelRequested(t) || deps_.clock.nowMonotonicUs() >= endUs)
                return false;
            deps_.bell.waitUntil(endUs);
        }
        return true;
    }

    SessionDeps       deps_;
    std::atomic<bool> ordered_{false};
};

} // namespace ubisum::session
