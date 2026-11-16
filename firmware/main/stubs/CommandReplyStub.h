// Temporary: removed when the command processor lands (spec "Commands and protocol").
#pragma once
#include "core/ICommandReply.h"
#include "core/ILog.h"

namespace ubisum {

class CommandReplyStub : public ICommandReply {
public:
    explicit CommandReplyStub(ILog& log) : log_(log) {}

    void ack(CmdSeq seq, IncidentId incident) override
    {
        log_.info(kTag, "would ACK %u (incident %u)", static_cast<unsigned>(seq), static_cast<unsigned>(incident));
    }
    void nack(CmdSeq seq, const CommandRefusal& refusal, IncidentId incident) override
    {
        if (refusal.reason == NackReason::InvalidCommand)
        {
            log_.info(kTag, "would NACK %u: InvalidCommand, %s, field %u (incident %u)", static_cast<unsigned>(seq),
                      invalidReasonName(refusal.invalid), static_cast<unsigned>(refusal.field),
                      static_cast<unsigned>(incident));
            return;
        }
        log_.info(kTag, "would NACK %u: %s (incident %u)", static_cast<unsigned>(seq), nackReasonName(refusal.reason),
                  static_cast<unsigned>(incident));
    }

private:
    static constexpr const char* kTag = "reply";
    ILog& log_;
};

} // namespace ubisum
