#include "core/assembly/LoopPorts.h"

namespace ubisum {

LoopPorts::LoopPorts(CoreInfrastructure& infra, const CommandProcessorDeps& commands)
    : commands_(commands),
      timerEventPort_(infra.timerPort())
{
    ports_.add(infra.bindingPort());
    ports_.add(infra.motionPort());
    ports_.add(infra.keySearchPort());
    ports_.add(infra.tamperPort());
    ports_.add(infra.powerPort());
    ports_.add(infra.otaPort());
    ports_.add(commands_);
    ports_.add(timerEventPort_);
    ports_.add(infra.faultPort());
}

} // namespace ubisum
