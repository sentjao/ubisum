#pragma once
#include "core/IFaultBacklog.h"
#include "core/ILog.h"
#include "core/IUtcClock.h"
#include "core/Types.h"
#include "core/commands/ICommandIntake.h"
#include "core/outbox/IOutboxQueue.h"
#include "protocol.pb.h"
#include "protocol/commands/ReplyCommands.h"
#include "protocol/reply/ReplyFaultCounter.h"
#include "protocol/reply/ReplyOutcome.h"
#include "protocol/reply/ReplyVerdict.h"
#include <expected>
#include <optional>
#include <span>

namespace ubisum::reply {

// Applies a reply's verdict, in this order: the clock, the batch's
// acknowledgement, fault_ack, then the commands handed to the processor. A
// signed refusal sets the clock only; a reply refused as a whole changes
// nothing. A part that fails is left out and the rest applies. The
// reply-fault counter counts each faulty signed reply once, with the last
// fault met; a fault-free signed reply resets it.
//
// One object, built once: it owns the reply's commands, which the processor
// borrows until it is idle again. The loop task only.
class ReplyApplier {
public:
    ReplyApplier(IUtcClock& clock, IOutboxQueue& outbox, IFaultBacklog& faults, ReplyFaultCounter& counter, ILog& log);

    // `batchSeqs`: the items of the batch the reply answers.
    ReplyOutcome apply(const std::expected<SoundReply, RefusedReply>& verdict, std::span<const ItemSeq> batchSeqs,
                       ICommandIntake& intake);

private:
    using Reason = ubisum_device_protocol_v1_ReplyFaultReason;

    ReplyOutcome refused(const RefusedReply& reply);
    ReplyOutcome refusal(const SoundReply& reply);
    ReplyOutcome acknowledgement(const SoundReply& reply, std::span<const ItemSeq> batchSeqs, ICommandIntake& intake);
    std::optional<Reason> setClock(const SoundReply& reply);
    std::optional<Reason> acknowledgeFaults(const SoundReply& reply);
    void countRefused(const RefusedReply& reply);
    void count(std::optional<Reason> fault);

    IUtcClock&               clock_;
    IOutboxQueue&            outbox_;
    IFaultBacklog&           faults_;
    ReplyFaultCounter&       counter_;
    ILog&                    log_;
    commands::ReplyCommands  commands_;
};

} // namespace ubisum::reply
