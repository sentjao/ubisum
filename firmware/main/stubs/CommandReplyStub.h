// Temporary: removed when the command processor lands (spec "Commands and protocol").
#pragma once
#include "core/ICommandReply.h"
#include "core/ILog.h"

namespace ubisum {

class CommandReplyStub : public ICommandReply {
public:
    explicit CommandReplyStub(ILog& log) : log_(log) {}

    void ack(CmdSeq seq) override { log_.info(kTag, "would ACK %u", static_cast<unsigned>(seq)); }
    void nack(CmdSeq seq, NackReason reason) override
    {
        log_.info(kTag, "would NACK %u: %s", static_cast<unsigned>(seq), nackReasonName(reason));
    }

private:
    static constexpr const char* kTag = "reply";
    ILog& log_;
};

} // namespace ubisum
