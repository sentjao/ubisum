#pragma once
#include "core/commands/ICommandIntake.h"
#include "core/commands/IReplyCommands.h"

namespace ubisum::fakes {

// The command processor seen from the reply reader: free or not, and what it
// was handed.
class FakeCommandIntake : public ICommandIntake {
public:
    bool idle = true;
    int  begins = 0;
    bool isIdle() const override { return idle; }
    void begin(IReplyCommands&) override { ++begins; }
};

} // namespace ubisum::fakes
