#include "core/assembly/CoreAssembly.h"

namespace ubisum {

CoreAssembly::CoreAssembly(CoreInfrastructure& infra, const Services& machineServices, const LoopSeams& seams,
                           std::span<ActivitySource* const> services)
    : infra_(infra),
      machineServices_(machineServices),
      seams_(seams),
      services_(services),
      forcedSleepState_(infra_.memory().forcedSleep),
      machine_(machineServices_),
      forcedPlanner_(machine_, seams_.externalPower, infra_.registry(), forcedSleepState_),
      regularPlanner_(infra_.ports(), infra_.registry(), machine_, seams_.externalPower, infra_.timers()),
      loop_(EventLoopDeps{infra_.platform().wake, infra_.ports(), infra_.timers(), machine_, infra_.registry(),
                          forcedPlanner_, regularPlanner_, infra_.platform().clock, seams_.watchdog,
                          infra_.breadcrumb(), infra_.faultSink(), seams_.radio, forcedSleepState_}),
      lastSleepCheck_(infra_.gate(), infra_.registry(), infra_.ports(), infra_.timers(), infra_.platform().clock)
{
}

void CoreAssembly::start(const StartInfo& info)
{
    infra_.faultRecord().initialize();
    if (info.kind == StartKind::ColdOrReset)
    {
        infra_.timers().clearOnResetPath();
    }
    for (ActivitySource* service : services_)
    {
        service->start();
    }
    infra_.timers().start();
    machine_.start(info, machineServices_.snapshots.load());
    if (info.kind == StartKind::DeepSleepWake)
    {
        infra_.faultRecord().announceUrgentFaultLostInSleep();
    }
}

} // namespace ubisum
