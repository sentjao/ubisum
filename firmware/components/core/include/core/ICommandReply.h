#pragma once
#include "core/Interface.h"
#include "core/Types.h"
#include <cstdint>

namespace ubisum {

enum class NackReason : uint8_t {
    Busy,           // OTA outside Guard.
    InvalidLimit,   // OTA limit not below maxAwakeMs(Service).
    LowBattery,     // OTA with too little charge.
    InvalidConfig,  // SET_CONFIG rejected.
};

// Replies to cloud commands; puts ACK / NACK into the outbox.
class ICommandReply : Interface {
public:
    virtual ~ICommandReply() = default;
    virtual void ack(CmdSeq seq) = 0;
    virtual void nack(CmdSeq seq, NackReason reason) = 0;
};

const char* nackReasonName(NackReason r);

} // namespace ubisum
