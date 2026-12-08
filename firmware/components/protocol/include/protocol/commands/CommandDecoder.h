#pragma once
#include "protocol.pb.h"
#include <cstdint>
#include <span>

namespace ubisum::commands {

// Stage 2 of reading a reply: one whole Command decoded from its place into
// the one command struct; the device holds one command at a time. nanopb
// applies protobuf's rules: the same body branch twice is merged, of two
// different branches the last counts, a branch this firmware does not know
// is skipped (no body).
//
// One object, built once and never on a stack: the struct is a kilobyte.
class CommandDecoder {
public:
    // False when the command does not decode: a length past its end, a value
    // longer than its buffer, of the wrong wire type or beyond its type.
    bool decode(std::span<const uint8_t> command);

    // The command last decoded; valid until the next decode.
    const ubisum_device_protocol_v1_Command& command() const { return command_; }

private:
    ubisum_device_protocol_v1_Command command_ = ubisum_device_protocol_v1_Command_init_zero;
};

} // namespace ubisum::commands
