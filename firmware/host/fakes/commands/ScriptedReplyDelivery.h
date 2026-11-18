#pragma once
#include "MatrixSibylla.h"
#include "commands/FakeReplyCommands.h"
#include "commands/ReplyCommand.h"
#include "core/commands/ICommandIntake.h"
#include "core/loop/IReplyDelivery.h"
#include "loop/Log.h"
#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

namespace ubisum::fakes {

// The reply delivery of the loop's pass, scripted: the replies waiting in the
// receive buffer, one at a time. An idle processor gets the next one, as the
// protocol would hand it over after the clock, the acknowledgement and the
// fault acknowledgement.
class ScriptedReplyDelivery : public IReplyDelivery {
public:
    explicit ScriptedReplyDelivery(Log* log = nullptr) : log_(log) {}

    std::deque<std::vector<ReplyCommand>> waiting;
    FakeReplyCommands current;   // The reply handed over last.
    int steps = 0;

    void step(uint64_t, ICommandIntake& commands) override
    {
        ++steps;
        if (log_)
        {
            log_->push_back("step");
        }
        if (waiting.empty() || !commands.isIdle())
            return;
        current.commands = std::move(waiting.front());
        current.decoded.clear();
        current.reads = 0;
        waiting.pop_front();
        commands.begin(current);
    }

private:
    Log* log_;
};

} // namespace ubisum::fakes
