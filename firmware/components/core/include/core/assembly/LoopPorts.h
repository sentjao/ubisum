#pragma once
#include "core/assembly/CoreInfrastructure.h"
#include "core/commands/CommandProcessor.h"
#include "core/loop/EventPorts.h"

namespace ubisum {

// Every port the loop takes events from, in the order of the round-robin walk:
// the sources' ports, the command processor, the timer port, the fault port
// last. The sources' ports live in the lower layer, where the services put
// their events; the command processor reads the machine, so it is built in the
// upper layer, after the machine -- and the walk with it.
class LoopPorts {
public:
    LoopPorts(CoreInfrastructure& infra, const CommandProcessorDeps& commands);

    LoopPorts(const LoopPorts&) = delete;
    LoopPorts& operator=(const LoopPorts&) = delete;

    PortSet&          ports() { return ports_; }
    CommandProcessor& commands() { return commands_; }

private:
    CommandProcessor commands_;
    TimerEventPort   timerEventPort_;
    PortSet          ports_;
};

} // namespace ubisum
