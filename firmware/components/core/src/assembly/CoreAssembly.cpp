#include "core/assembly/CoreAssembly.h"

namespace ubisum {

CoreAssembly::CoreAssembly(CoreInfrastructure& infra, const Services& machineServices, const LoopSeams& seams,
                           std::span<ActivitySource* const> services)
    : infra_(infra),
      machineServices_(machineServices),
      seams_(seams),
      services_(services),
      forcedSleepState_(infra_.memory().forcedSleep),
      startFactsReader_(infra_.platform().chip, infra_.memory().forcedSleep),
      crashGuard_(infra_.platform().crashCounter, infra_.faultSink(), forcedSleepState_),
      machine_(machineServices_),
      forcedPlanner_(machine_, seams_.externalPower, infra_.registry(), forcedSleepState_),
      regularPlanner_(infra_.ports(), infra_.registry(), machine_, seams_.externalPower, infra_.timers()),
      loop_(EventLoopDeps{infra_.platform().wake, infra_.ports(), infra_.timers(), machine_, infra_.registry(),
                          forcedPlanner_, regularPlanner_, infra_.platform().clock, seams_.watchdog,
                          infra_.breadcrumb(), infra_.faultSink(), seams_.radio, forcedSleepState_}),
      lastSleepCheck_(infra_.gate(), infra_.registry(), infra_.ports(), infra_.timers(), infra_.platform().clock)
{
}

void CoreAssembly::logStartFacts()
{
    const ImageFingerprint& i = facts_.image;
    machineServices_.log.info("start", "reason %s, wake 0x%02x, image %02x%02x%02x%02x%s",
                              resetReasonName(facts_.resetReason), static_cast<unsigned>(facts_.wake),
                              static_cast<unsigned>(i[0]), static_cast<unsigned>(i[1]), static_cast<unsigned>(i[2]),
                              static_cast<unsigned>(i[3]), facts_.imagePendingVerify ? " waiting to be confirmed" : "");
}

SleepPlan CoreAssembly::enterSafeMode()
{
    infra_.faultSink().record(FaultKind::SafeMode, crashGuard_.faultsInRow());
    machineServices_.log.warn("start", "safe mode: %u faults in a row",
                              static_cast<unsigned>(crashGuard_.faultsInRow()));
    seams_.radio.forceOff();
    const uint64_t pauseUs = forcedBackoffUs(crashGuard_.safeModePauseStep());
    const SleepPlan plan = SleepPlan::safeMode(infra_.platform().clock.nowMonotonicUs() + pauseUs);
    forcedSleepState_.setMark();
    return plan;
}

std::optional<SleepPlan> CoreAssembly::start()
{
    facts_ = startFactsReader_.read();
    logStartFacts();
    infra_.faultRecord().initialize();
    if (crashGuard_.onStart(facts_))
        return enterSafeMode();

    if (facts_.kind == StartKind::ColdOrReset)
    {
        infra_.timers().clearOnResetPath();
        forcedSleepState_.clearMark();
    }
    for (ActivitySource* service : services_)
    {
        service->start();
    }
    infra_.timers().start();
    if (facts_.kind == StartKind::ColdOrReset)
    {
        infra_.faultPort().clear();
    }

    StartInfo info;
    info.kind = facts_.kind;
    info.resetReason = facts_.resetReason;
    machine_.start(info, machineServices_.snapshots.load());
    if (facts_.kind == StartKind::DeepSleepWake)
    {
        infra_.faultRecord().announceUrgentFaultLostInSleep();
    }
    return std::nullopt;
}

} // namespace ubisum
