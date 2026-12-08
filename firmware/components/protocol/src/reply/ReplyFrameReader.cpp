#include "protocol/reply/ReplyFrameReader.h"
#include <pb_decode.h>
#include <limits>

namespace ubisum::reply {

std::optional<ReplyFrameReader::Failure> ReplyFrameReader::read(std::span<const uint8_t> payload)
{
    header_  = ubisum_device_protocol_v1_Reply_init_zero;
    places_  = {};
    count_   = 0;
    tooMany_ = false;
    window_.emplace(payload);
    faultAck_.reset(payload);

    header_.commands.funcs.decode = &ReplyFrameReader::recordCommand;
    header_.commands.arg          = this;
    faultAck_.attach(header_);

    pb_istream_t stream = pb_istream_from_buffer(payload.data(), payload.size());
    if (pb_decode(&stream, ubisum_device_protocol_v1_Reply_fields, &header_))
        return std::nullopt;
    count_ = 0;
    return tooMany_ ? Failure::TooManyCommands : Failure::BrokenFrame;
}

bool ReplyFrameReader::recordCommand(pb_istream_t* stream, const pb_field_t*, void** arg)
{
    return static_cast<ReplyFrameReader*>(*arg)->record(*stream);
}

bool ReplyFrameReader::record(pb_istream_t& stream)
{
    // A command of another wire type is a copy on nanopb's stack, not a
    // window into the payload: a place there would dangle.
    if (!window_ || !window_->contains(stream))
        return false;
    if (count_ == places_.size())
    {
        tooMany_ = true;
        return false;
    }
    CommandPlace& place = places_[count_];
    place        = CommandPlace{};
    place.offset = static_cast<uint16_t>(window_->offsetOf(stream));
    place.length = static_cast<uint16_t>(stream.bytes_left);
    if (!readCommand(stream, place))
        return false;
    ++count_;
    return true;
}

// Only the number and the body's field number; every field is walked, so a
// length running past the end of the command breaks the frame here.
bool ReplyFrameReader::readCommand(pb_istream_t& stream, CommandPlace& place)
{
    while (stream.bytes_left > 0)
    {
        pb_wire_type_t wireType = PB_WT_VARINT;
        uint32_t       tag      = 0;
        bool           eof      = false;
        if (!pb_decode_tag(&stream, &wireType, &tag, &eof) || eof)
            return false;
        switch (tag) {
        case ubisum_device_protocol_v1_Command_cmd_seq_tag: {
            uint64_t value = 0;
            if (wireType != PB_WT_VARINT || !pb_decode_varint(&stream, &value))
                return false;
            // Above 32 bits (e.g. the 10-byte form of -1) does not read as a cmd_seq.
            if (value > std::numeric_limits<uint32_t>::max())
                return false;
            place.hasCmdSeq = true;
            place.cmdSeq    = static_cast<uint32_t>(value);
            break;
        }
        case ubisum_device_protocol_v1_Command_stolen_tag:
        case ubisum_device_protocol_v1_Command_close_incident_tag:
        case ubisum_device_protocol_v1_Command_close_stolen_tag:
        case ubisum_device_protocol_v1_Command_set_config_tag:
        case ubisum_device_protocol_v1_Command_ota_tag:
            place.bodyTag = tag;
            if (!pb_skip_field(&stream, wireType))
                return false;
            break;
        default:
            if (!pb_skip_field(&stream, wireType))
                return false;
            break;
        }
    }
    return true;
}

} // namespace ubisum::reply
