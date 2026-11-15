#pragma once
#include "core/Interface.h"
#include "core/Types.h"
#include <cstdint>

namespace ubisum {

// New values go to the end only, in the order of the wire enumeration.
enum class NackReason : uint8_t {
    Busy,            // OTA outside Guard.
    InvalidLimit,    // OTA limit not below maxAwakeMs(Service).
    LowBattery,      // OTA with too little charge.
    InvalidConfig,   // SET_CONFIG rejected.
    UnknownCommand,  // The command processor does not know the command.
    InvalidCommand,  // The command is known but its body is not; see InvalidReason.
    Stolen,          // CLOSE_INCIDENT while the owner has reported a theft.
};

// Why a known command was refused as invalid. Field numbers refer to the
// command's body; Undecodable has none.
enum class InvalidReason : uint8_t {
    FieldMissing,
    FieldOutOfRange,
    Undecodable,
};

// Replies to cloud commands; puts ACK / NACK into the outbox.
class ICommandReply : Interface {
public:
    virtual ~ICommandReply() = default;
    virtual void ack(CmdSeq seq) = 0;
    virtual void nack(CmdSeq seq, NackReason reason) = 0;
};

const char* nackReasonName(NackReason r);
const char* invalidReasonName(InvalidReason r);

} // namespace ubisum
