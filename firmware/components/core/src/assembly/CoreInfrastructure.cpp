#include "core/assembly/CoreInfrastructure.h"

namespace ubisum {

void CoreInfrastructure::TracedFaultSink::record(FaultKind kind, uint16_t detail)
{
    record_.record(kind, detail);
    trace_.faultRecorded(kind, detail);
}

void CoreInfrastructure::TracedBreadcrumb::beginHandling(EventType eventType, State state, Movement movement,
                                                         PowerMode power)
{
    crumb_.beginHandling(eventType, state, movement, power);
    trace_.handling(eventType, state, movement, power);
}

void CoreInfrastructure::TracedBreadcrumb::endHandling()
{
    crumb_.endHandling();
}

CoreInfrastructure::CoreInfrastructure(const CorePlatform& platform, const CoreMemory& memory,
                                       const CoreLocks& locks)
    : platform_(platform),
      memory_(memory),
      locks_(locks),
      faultPort_(platform_.wake),
      faultRecord_(memory_.faultRecord, memory_.breadcrumb, locks_.faultRecord, faultPort_,
                   platform_.recordLives, platform_.random),
      faultSink_(faultRecord_, platform_.trace),
      breadcrumb_(faultRecord_, platform_.trace),
      registry_(faultSink_, faultRecord_, locks_.registry),
      gate_(platform_.gateSync, platform_.tasks),
      timerPort_(locks_.timerPort),
      timers_(TimerServiceDeps{memory_.timerTable, locks_.timers, timerPort_, platform_.wake, platform_.clock,
                               faultSink_, platform_.tasks}),
      activityDeps_{registry_, gate_, platform_.wake, platform_.clock},
      bindingPort_(locks_.binding, platform_.wake, faultSink_),
      motionPort_(locks_.motion, platform_.wake, faultSink_),
      keySearchPort_(locks_.keySearch, platform_.wake, faultSink_),
      tamperPort_(locks_.tamperA, locks_.tamperB, platform_.wake, faultSink_),
      powerPort_(locks_.charge, locks_.externalPower, platform_.wake, faultSink_),
      otaPort_(locks_.ota, platform_.wake, faultSink_),
      commandPort_(locks_.command, platform_.wake, faultSink_),
      timerEventPort_(timerPort_)
{
    ports_.add(bindingPort_);
    ports_.add(motionPort_);
    ports_.add(keySearchPort_);
    ports_.add(tamperPort_);
    ports_.add(powerPort_);
    ports_.add(otaPort_);
    ports_.add(commandPort_);
    ports_.add(timerEventPort_);
    ports_.add(faultPort_);
}

} // namespace ubisum
