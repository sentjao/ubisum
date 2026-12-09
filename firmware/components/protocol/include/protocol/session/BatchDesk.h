#pragma once
#include "core/IClock.h"
#include "core/ICommandSeqView.h"
#include "core/IFaultBacklog.h"
#include "core/ILog.h"
#include "core/IUtcClock.h"
#include "core/commands/ICommandIntake.h"
#include "core/loop/IWakeSignal.h"
#include "core/numbers/BootEpoch.h"
#include "core/numbers/NumberBlock.h"
#include "core/outbox/IOutboxQueue.h"
#include "protocol/batch/BatchWriter.h"
#include "protocol/batch/StatusFacts.h"
#include "protocol/envelope/EnvelopeWriter.h"
#include "protocol/envelope/ISigner.h"
#include "protocol/envelope/Kid.h"
#include "protocol/reply/ReplyFaultCounter.h"
#include "protocol/session/BuiltBatch.h"
#include "protocol/session/OutboxBatchItems.h"
#include <atomic>
#include <cstdint>
#include <optional>

namespace ubisum::session {

// What the desk reads to build a batch.
struct BatchDeskDeps {
    IOutboxQueue&                   outbox;
    IFaultBacklog&                  faults;
    NumberBlock&                    batchIds;
    const BootEpoch&                bootEpoch;
    const IClock&                   clock;
    const IUtcClock&                utc;
    const reply::ReplyFaultCounter& replyFaults;
    envelope::ISigner&              signer;
    IWakeSignal&                    loopWake;
    ILog&                           log;
};

// The loop's answer: a batch, or none; and whether an item of priority high
// or above still waits (after a probe, or when no batch was built).
struct DeskAnswer {
    std::optional<BuiltBatch> batch;
    bool                      highPriorityLeft = false;
};

// Builds the session's batches on the loop task, where the outbox and the
// machine's state are the loop's own, and never while the processor holds a
// reply. The session asks; a pass of the loop builds:
//
//   Free      -- the session may ask;
//   Requested -- the loop's: built by step() once the processor is idle;
//   Probing   -- the loop's: only whether a high item waits;
//   Answered  -- a batch, or none (an empty outbox, no batch number, no
//                identity), waits for the session;
//   Free      -- the session took it; the batch's bytes are the session's
//                until it asks again.
//
// A session whose time ran out abandons its request [FC1-1]: an answer not
// taken is dropped; a request the loop still holds becomes Abandoned, and the
// loop's next pass drops what it built and frees the desk.
//
// One object, built once: it owns the request buffer.
class BatchDesk {
public:
    // `deviceId`: none when the device has no identity -- nothing is built.
    BatchDesk(const BatchDeskDeps& deps, std::optional<envelope::Kid> deviceId, const batch::DeviceIdentity& image);

    // Before the loop runs: the machine's last command number, for the header.
    void bindCommandSeq(const ICommandSeqView& commandSeq) { commandSeq_ = &commandSeq; }

    // Before the loop runs: the session's task, rung when an answer is ready.
    void bindSessionBell(IWakeSignal& bell) { sessionBell_ = &bell; }

    // The session's task.
    bool request();
    // Asks only whether an item of priority high or above waits; builds nothing.
    bool requestProbe();
    bool isFree() const;
    bool isAnswered() const;
    // The answer, once. Nothing when not answered.
    std::optional<DeskAnswer> take();
    // The session's time ran out: its request, answered or not, is dropped.
    void abandon();

    // The loop task.
    void step(ICommandIntake& commands);

private:
    enum class State : uint8_t { Free, Requested, Probing, Answered, Abandoned };

    void answered();

    bool ask(State asked);

    std::optional<BuiltBatch> build();
    batch::BatchHeader        header(uint32_t batchId, uint32_t bootEpoch) const;

    BatchDeskDeps                 deps_;
    std::optional<envelope::Kid>  deviceId_;
    const ICommandSeqView*        commandSeq_ = nullptr;
    batch::StatusFacts            status_;
    OutboxBatchItems              items_;
    batch::BatchWriter            writer_;
    envelope::EnvelopeWriter      envelope_;
    IWakeSignal*                  sessionBell_ = nullptr;
    std::atomic<State>            state_{State::Free};
    DeskAnswer                    answer_;
};

} // namespace ubisum::session
