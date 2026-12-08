#include "protocol/reply/ReplyReader.h"
#include "protocol/constants/ProtocolLimits.h"
#include "protocol/reply/ReplyHeaderCheck.h"
#include "protocol/version/VersionReader.h"

namespace ubisum::reply {

namespace {

RefusedReply refused(ReplyClass replyClass, ubisum_device_protocol_v1_ReplyFaultReason reason)
{
    RefusedReply reply;
    reply.replyClass = replyClass;
    reply.reason     = reason;
    return reply;
}

} // namespace

ReplyReader::ReplyReader(const envelope::ICloudKeyStore& keys)
    : envelope_(keys)
{
}

std::expected<SoundReply, RefusedReply> ReplyReader::read(std::span<const uint8_t> message, const SentBatch& sent)
{
    const std::expected<std::span<const uint8_t>, envelope::EnvelopeFault> payload = envelope_.read(message);
    if (!payload)
    {
        RefusedReply reply;
        reply.replyClass    = ReplyClass::Unverified;
        reply.envelopeFault = payload.error();
        return std::unexpected(reply);
    }

    // The version first: nothing else of the payload means anything in another version.
    const version::ProbedVersion version = version::VersionReader::read(*payload);
    if (version.kind == version::ProbedVersion::Kind::DoesNotDecode)
        return std::unexpected(refused(ReplyClass::BreaksContract, ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_BROKEN_FRAME));
    if (version.kind == version::ProbedVersion::Kind::NotSet || version.v != constants::kProtocolVersion)
        return std::unexpected(refused(ReplyClass::BreaksContract, ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_VERSION_MISMATCH));

    if (const std::optional<ReplyFrameReader::Failure> failure = frame_.read(*payload))
    {
        const auto reason = *failure == ReplyFrameReader::Failure::TooManyCommands
                                ? ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_TOO_MANY_COMMANDS
                                : ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_BROKEN_FRAME;
        return std::unexpected(refused(ReplyClass::BreaksContract, reason));
    }

    const ubisum_device_protocol_v1_Reply& header = frame_.header();
    const std::expected<ReplyKind, ubisum_device_protocol_v1_ReplyFaultReason> kind = ReplyHeaderCheck::shape(header);
    if (!kind)
        return std::unexpected(refused(ReplyClass::BreaksContract, kind.error()));
    if (const auto mismatch = ReplyHeaderCheck::binding(header, *kind, sent))
        return std::unexpected(refused(ReplyClass::NotThisBatch, *mismatch));

    SoundReply reply;
    reply.kind    = *kind;
    reply.payload = *payload;
    if (header.has_server_time_unix_s && header.server_time_unix_s >= constants::kTimeFloorUnixS)
        reply.serverTimeUnixS = header.server_time_unix_s;
    if (*kind == ReplyKind::Refusal)
    {
        reply.refusalReason = header.refusal_reason;
        return reply;
    }
    reply.faultAckState = frame_.faultAck().state();
    if (reply.faultAckState == FaultAckDecoder::State::Sound)
        reply.faultAck = &frame_.faultAck().value();
    reply.commands = frame_.commands();
    return reply;
}

} // namespace ubisum::reply
