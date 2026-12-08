#pragma once
#include "protocol.pb.h"
#include "protocol/constants/ProtocolLimits.h"
#include "protocol/reply/CommandPlace.h"
#include "protocol/reply/FaultAckDecoder.h"
#include "protocol/reply/PayloadWindow.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::reply {

// Stage 1 of reading a reply, the frame: the whole payload walked with
// nanopb. The small header fields go into the Reply struct; for each command
// its number, its body's field number and the place of the whole Command are
// recorded (the places table, up to 16); fault_ack is decoded by its own
// decoder. A header field longer than its buffer or of the wrong wire type, a
// length running past the end, a cmd_seq that does not read as a 32-bit
// number, or commands of a wire type other than length-delimited: the frame
// is broken.
class ReplyFrameReader {
public:
    enum class Failure : uint8_t {
        BrokenFrame,
        TooManyCommands,
    };

    // Nothing when the frame reads. The places and the header stay valid
    // until the next read; the places point into this payload.
    std::optional<Failure> read(std::span<const uint8_t> payload);

    const ubisum_device_protocol_v1_Reply& header() const { return header_; }
    std::span<const CommandPlace>          commands() const { return std::span<const CommandPlace>(places_.data(), count_); }
    const FaultAckDecoder&                 faultAck() const { return faultAck_; }

private:
    static bool recordCommand(pb_istream_t* stream, const pb_field_t* field, void** arg);
    bool record(pb_istream_t& stream);
    static bool readCommand(pb_istream_t& stream, CommandPlace& place);

    ubisum_device_protocol_v1_Reply                              header_ = ubisum_device_protocol_v1_Reply_init_zero;
    std::array<CommandPlace, constants::kMaxCommandsPerReply>    places_ = {};
    size_t                                                       count_  = 0;
    bool                                                         tooMany_ = false;
    std::optional<PayloadWindow>                                 window_;
    FaultAckDecoder                                              faultAck_;
};

} // namespace ubisum::reply
