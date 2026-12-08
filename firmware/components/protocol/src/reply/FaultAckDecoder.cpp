#include "protocol/reply/FaultAckDecoder.h"
#include <pb_decode.h>

namespace ubisum::reply {

void FaultAckDecoder::reset(std::span<const uint8_t> payload)
{
    window_.emplace(payload);
    faultAck_  = ubisum_device_protocol_v1_FaultAck_init_zero;
    seen_      = false;
    malformed_ = false;
}

void FaultAckDecoder::attach(ubisum_device_protocol_v1_Reply& reply)
{
    reply.fault_ack.funcs.decode = &FaultAckDecoder::decodePiece;
    reply.fault_ack.arg          = this;
}

FaultAckDecoder::State FaultAckDecoder::state() const
{
    if (!seen_)
        return State::Absent;
    if (malformed_)
        return State::Malformed;
    if (!faultAck_.has_record_id || faultAck_.record_id == 0 || faultAck_.fault_ids_count == 0)
        return State::Malformed;
    for (pb_size_t i = 0; i < faultAck_.fault_ids_count; ++i)
    {
        if (faultAck_.fault_ids[i] == 0)
            return State::Malformed;
    }
    return State::Sound;
}

bool FaultAckDecoder::decodePiece(pb_istream_t* stream, const pb_field_t*, void** arg)
{
    static_cast<FaultAckDecoder*>(*arg)->piece(*stream);
    // The piece is always read to its end: a bad piece never breaks the frame.
    return pb_read(stream, nullptr, stream->bytes_left);
}

void FaultAckDecoder::piece(pb_istream_t& stream)
{
    seen_ = true;
    if (malformed_)
        return;
    if (!window_ || !window_->contains(stream))
    {
        malformed_ = true;
        return;
    }
    // A copy: a failure inside a nested length leaves the copy, not the
    // callback's own stream, in a state that cannot be drained.
    pb_istream_t copy = stream;
    if (!pb_decode_ex(&copy, ubisum_device_protocol_v1_FaultAck_fields, &faultAck_, PB_DECODE_NOINIT))
        malformed_ = true;
}

} // namespace ubisum::reply
