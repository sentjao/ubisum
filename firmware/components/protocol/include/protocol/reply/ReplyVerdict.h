#pragma once
#include "protocol.pb.h"
#include "protocol/envelope/EnvelopeReader.h"
#include "protocol/reply/CommandPlace.h"
#include "protocol/reply/FaultAckDecoder.h"
#include "protocol/reply/ReplyHeaderCheck.h"
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::reply {

// The three classes of a refused reply.
enum class ReplyClass : uint8_t {
    Unverified     = 1,  // origin unknown: the envelope fails
    NotThisBatch   = 2,  // signed, but about another batch or device
    BreaksContract = 3,  // signed, but breaking the contract: our server's fault
};

// A reply refused as a whole: nothing of it applies.
struct RefusedReply {
    ReplyClass                                                replyClass = ReplyClass::Unverified;
    std::optional<envelope::EnvelopeFault>                    envelopeFault;  // Class 1.
    std::optional<ubisum_device_protocol_v1_ReplyFaultReason> reason;         // Classes 2 and 3: the counter's reason.

    // Only what another path could fix counts toward the backup path.
    bool countsTowardBackupPath() const { return replyClass != ReplyClass::BreaksContract; }
};

// A reply whose signature, version, frame, header and binding hold. Its parts
// are views into the payload and the reader, valid until the next read.
struct SoundReply {
    ReplyKind kind = ReplyKind::Acknowledgement;

    // The server's time; nothing when it is missing or below the time floor
    // (the partial fault ServerTimeInvalid, in an acknowledgement and a
    // refusal alike).
    std::optional<int64_t> serverTimeUnixS;

    // A refusal's reason as received: a reason this firmware does not know,
    // or 0, is still a refusal.
    ubisum_device_protocol_v1_BatchRefusalReason refusalReason = ubisum_device_protocol_v1_BatchRefusalReason_BATCH_REFUSAL_REASON_UNSPECIFIED;

    // An acknowledgement's fault_ack and commands; a refusal's are ignored,
    // without a verdict: Absent and none.
    FaultAckDecoder::State                     faultAckState = FaultAckDecoder::State::Absent;
    const ubisum_device_protocol_v1_FaultAck*  faultAck      = nullptr;  // Only when Sound.
    std::span<const CommandPlace>              commands;
    std::span<const uint8_t>                   payload;

    bool serverTimeInvalid() const { return !serverTimeUnixS; }
    bool faultAckInvalid() const { return faultAckState == FaultAckDecoder::State::Malformed; }
};

} // namespace ubisum::reply
