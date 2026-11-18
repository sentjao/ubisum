#pragma once
#include "MatrixSibylla.h"
#include "commands/ReplyCommand.h"
#include "core/Types.h"
#include "core/commands/DecodedCommand.h"
#include "core/commands/IReplyCommands.h"
#include <cstdint>
#include <utility>
#include <vector>

namespace ubisum::fakes {

// A reply's commands, scripted. Counts what the processor asked for.
class FakeReplyCommands : public IReplyCommands {
public:
    FakeReplyCommands() = default;
    explicit FakeReplyCommands(std::vector<ReplyCommand> c) : commands(std::move(c)) {}

    std::vector<ReplyCommand> commands;
    std::vector<uint8_t>      decoded;     // The indexes decode() was asked for, in order.
    mutable int               reads = 0;   // Calls of count() and seq().

    uint8_t count() const override
    {
        ++reads;
        return static_cast<uint8_t>(commands.size());
    }
    CmdSeq seq(uint8_t index) const override
    {
        ++reads;
        return commands.at(index).seq;
    }
    DecodedCommand decode(uint8_t index) override
    {
        decoded.push_back(index);
        return commands.at(index).command;
    }
};

} // namespace ubisum::fakes
