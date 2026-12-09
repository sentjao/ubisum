#pragma once
#include "core/Types.h"
#include "core/loop/IReplyDelivery.h"
#include "core/loop/IWakeSignal.h"
#include "protocol/constants/ProtocolLimits.h"
#include "protocol/reply/ReplyApplier.h"
#include "protocol/reply/ReplyOutcome.h"
#include "protocol/reply/ReplyReader.h"
#include "protocol/reply/SentBatch.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::reply {

// The reply's way from the session's task to the loop and its outcome's way
// back. The receive buffer passes between them through one state:
//
//   Free     -- the session's: its transport fills the buffer;
//   Posted   -- the loop's: read and applied by step() once the processor is idle;
//   Answered -- the outcome waits for the session;
//   Settling -- the session took it; the processor may still hold the commands,
//               which point into the buffer;
//   Free     -- step() saw the processor idle again.
//
// A session whose time ran out abandons its reply: one the loop has not
// started to apply is dropped unread - a failed exchange, its items stay; one
// it has started to apply is applied in full (it cannot stop halfway, and the
// reply is genuine) and settles as if taken.
//
// The writes before each change are published by it. The batch's numbers
// stay the session's own memory, borrowed from post() until takeOutcome().
//
// One object, built once: it owns the receive buffer.
class ReplyDelivery : public IReplyDelivery {
public:
    ReplyDelivery(ReplyReader& reader, ReplyApplier& applier, IWakeSignal& loopWake);

    // Before the loop runs: the session's task, rung when the outcome is
    // ready and when the buffer is free again.
    void bindSessionBell(IWakeSignal& bell) { sessionBell_ = &bell; }

    // The session's task.

    // The buffer is the session's to fill.
    bool isFree() const;

    // Valid to fill while isFree().
    std::span<uint8_t> receiveBuffer() { return buffer_; }

    // Hands the reply to the loop and rings it: `length` bytes of the buffer,
    // the batch they answer and its items' numbers. Refused, with nothing
    // changed, when the buffer is not the session's or the length is above it.
    bool post(size_t length, const SentBatch& sent, std::span<const ItemSeq> batchSeqs);

    // The outcome of the reply posted, once; nothing before the loop applied it.
    std::optional<ReplyOutcome> takeOutcome();

    // The session's time ran out: the reply posted is dropped, or settles.
    void abandon();

    // The loop task.
    void step(uint64_t nowUs, ICommandIntake& commands) override;

private:
    enum class State : uint8_t { Free, Posted, Answered, Settling, Abandoned };

    void ringSession();

    ReplyReader&                                reader_;
    ReplyApplier&                               applier_;
    IWakeSignal&                                loopWake_;
    IWakeSignal*                                sessionBell_ = nullptr;
    std::atomic<State>                          state_{State::Free};
    std::array<uint8_t, constants::kReplyLimit> buffer_{};
    size_t                                      length_ = 0;
    SentBatch                                   sent_;
    std::span<const ItemSeq>                    batchSeqs_;
    ReplyOutcome                                outcome_ = ReplyOutcome::Unverified;
};

} // namespace ubisum::reply
