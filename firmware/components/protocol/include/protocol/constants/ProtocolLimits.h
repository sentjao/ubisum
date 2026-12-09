#pragma once
#include "protocol.pb.h"
#include <cstddef>
#include <cstdint>

// The protocol's constants and size budgets. The bounds of the messages are
// the contract's (nanopb's counts and _size macros); these are the limits of
// the exchange around them and the maxima the budgets are proved with.
namespace ubisum::constants {

// The version this firmware writes in field 1 of every top-level message.
inline constexpr uint32_t kProtocolVersion = 1;

// How long the device waits for the reply to a batch; sent in the batch header.
inline constexpr uint32_t kReplyTimeoutS = 30;

// The whole COSE body of a request and of a reply, until the modem is
// measured. The reply limit is the receive buffer: a later firmware never
// makes it smaller.
inline constexpr size_t kRequestLimit = 4096;
inline constexpr size_t kReplyLimit = 4096;

// The COSE_Sign1 around a payload of 256 to 65 535 bytes (93 below 256).
inline constexpr size_t kEnvelopeOverhead = 94;
inline constexpr size_t kBatchPayloadBudget = kRequestLimit - kEnvelopeOverhead;
inline constexpr size_t kReplyPayloadBudget = kReplyLimit - kEnvelopeOverhead;

// The bounds of the two callback lists, which nanopb cannot count.
inline constexpr size_t kMaxItemsPerBatch = 256;
inline constexpr size_t kMaxCommandsPerReply = 16;

// 2026-01-01 00:00:00 UTC. The device never writes a time below it, and does
// not set its clock from one.
inline constexpr int64_t kTimeFloorUnixS = 1767225600;

// The largest encoding of each header without its callback lists. nanopb has
// no _size for a message with a callback field, so these are pinned by a PC
// test that encodes each header with every field at its maximum: a new
// header field fails that test until the constant follows.
inline constexpr size_t kBatchHeaderMax = 76;
// The acknowledgement's header with fault_ack at its maximum; a refusal and a
// deferral carry no fault_ack and are smaller.
inline constexpr size_t kReplyHeaderMax = 272;
// An item's own fields without its body, every one at its maximum.
inline constexpr size_t kItemHeaderMax = 40;

// A submessage inside its parent: the tag (one byte below field 16) and the
// length as a varint, two bytes up to 16 383.
inline constexpr size_t kSubmessageFrame = 3;
inline constexpr size_t kItemInBatchMax = ubisum_device_protocol_v1_Item_size + kSubmessageFrame;
inline constexpr size_t kCommandInReplyMax = ubisum_device_protocol_v1_Command_size + kSubmessageFrame;
inline constexpr size_t kFaultAckInReplyMax = ubisum_device_protocol_v1_FaultAck_size + kSubmessageFrame;

// An item in a batch whose body is the given branch at its maximum.
inline constexpr size_t itemInBatchMax(size_t bodySize)
{
    return kItemHeaderMax + bodySize + kSubmessageFrame + kSubmessageFrame;
}

// A command's outcome as an item: an ACK or a NACK, the larger.
inline constexpr size_t kOutcomeItemMax =
    itemInBatchMax(ubisum_device_protocol_v1_CommandNack_size > ubisum_device_protocol_v1_CommandAck_size
                       ? ubisum_device_protocol_v1_CommandNack_size
                       : ubisum_device_protocol_v1_CommandAck_size);

} // namespace ubisum::constants
