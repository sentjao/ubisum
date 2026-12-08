#pragma once
#include "core/Types.h"
#include "protocol.pb.h"
#include <array>
#include <cstdint>
#include <optional>

namespace ubisum::batch {

// What the batch header says. 0 in a number means "none", as everywhere in
// the firmware: the writer leaves such a field unset.
struct BatchHeader {
    std::array<uint8_t, 16>                deviceId = {};  // The device's GUID, the same 16 bytes as the kid.
    uint32_t                               bootEpoch = 0;
    uint32_t                               batchId   = 0;
    CmdSeq                                 lastCmdSeq = 0;  // L; 0 before the first accepted command.
    std::optional<std::array<uint8_t, 16>> configHash;      // Not before the first accepted configuration.
    // The reply-fault counter: the count is always written, the reason exactly when the count is at least 1.
    uint32_t                                                  replyFaultCount = 0;
    std::optional<ubisum_device_protocol_v1_ReplyFaultReason> lastReplyFault;
};

} // namespace ubisum::batch
