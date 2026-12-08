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

// Builds the session's batches on the loop task, where the outbox and the
// machine's state are the loop's own, and never while the processor holds a
// reply. The session asks; a pass of the loop builds:
//
//   Free      -- the session may ask;
//   Requested -- the loop's: built by step() once the processor is idle;
//   Answered  -- a batch, or none (an empty outbox, no batch number, no
//                identity), waits for the session;
//   Free      -- the session took it; the batch's bytes are the session's
//                until it asks again.
//
// One object, built once: it owns the request buffer.
class BatchDesk {
public:
    // `deviceId`: none when the device has no identity -- nothing is built.
    BatchDesk(const BatchDeskDeps& deps, std::optional<envelope::Kid> deviceId, const batch::DeviceIdentity& image);

    // Before the loop runs: the machine's last command number, for the header.
    void bindCommandSeq(const ICommandSeqView& commandSeq) { commandSeq_ = &commandSeq; }

    // The session's task.
    bool request();
    bool isAnswered() const;
    // The answer, once: a batch, or none. Nothing when not answered.
    std::optional<BuiltBatch> take();

    // The loop task.
    void step(ICommandIntake& commands);

private:
    enum class State : uint8_t { Free, Requested, Answered };

    std::optional<BuiltBatch> build();
    batch::BatchHeader        header(uint32_t batchId) const;

    BatchDeskDeps                 deps_;
    std::optional<envelope::Kid>  deviceId_;
    const ICommandSeqView*        commandSeq_ = nullptr;
    batch::StatusFacts            status_;
    OutboxBatchItems              items_;
    batch::BatchWriter            writer_;
    envelope::EnvelopeWriter      envelope_;
    std::atomic<State>            state_{State::Free};
    std::optional<BuiltBatch>     built_;
};

} // namespace ubisum::session
