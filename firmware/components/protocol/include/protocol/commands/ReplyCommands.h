#pragma once
#include "core/commands/IReplyCommands.h"
#include "protocol.pb.h"
#include "protocol/commands/CommandDecoder.h"
#include "protocol/reply/CommandPlace.h"
#include <cstdint>
#include <optional>
#include <span>

namespace ubisum::commands {

// The commands of a sound acknowledgement, as the command processor takes
// them: their numbers, and each body decoded and judged only when its turn
// comes. The numbers are checked when the reply is loaded: a command without
// cmd_seq or with 0, or numbers not strictly ascending, and no command of the
// reply is offered (the partial fault; the rest of the reply still applies).
//
// One object, built once: it owns the command decoder. It borrows the places
// and the payload; the reply reader keeps both until the processor is idle.
class ReplyCommands : public IReplyCommands {
public:
    // Nothing when the numbers hold; otherwise the partial fault, and the
    // count is 0.
    std::optional<ubisum_device_protocol_v1_ReplyFaultReason> load(std::span<const reply::CommandPlace> places,
                                                                   std::span<const uint8_t>            payload);

    uint8_t        count() const override;
    CmdSeq         seq(uint8_t index) const override;
    DecodedCommand decode(uint8_t index) override;

private:
    static std::optional<ubisum_device_protocol_v1_ReplyFaultReason> checkNumbers(std::span<const reply::CommandPlace> places);
    static DecodedCommand toCore(const ubisum_device_protocol_v1_Command& command);

    std::span<const reply::CommandPlace> places_;
    std::span<const uint8_t>             payload_;
    CommandDecoder                       decoder_;
};

} // namespace ubisum::commands
