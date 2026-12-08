#pragma once
#include <cstdint>

namespace ubisum::reply {

// One command as the frame found it: its number and the field number of its
// body (the last of each, if one repeats, as protobuf reads them), and the
// place of the whole Command in the payload. Nothing of the body is decoded
// here; each command is decoded from its place, one at a time, later.
struct CommandPlace {
    bool     hasCmdSeq = false;
    uint32_t cmdSeq    = 0;
    uint32_t bodyTag   = 0;  // 0: no body field seen.
    uint16_t offset    = 0;
    uint16_t length    = 0;
};

} // namespace ubisum::reply
