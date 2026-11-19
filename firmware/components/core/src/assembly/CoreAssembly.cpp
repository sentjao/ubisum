#include "core/assembly/CoreAssembly.h"
#include "core/Event.h"
#include "core/StoreErrorCodes.h"
#include "core/Types.h"
#include "core/loop/FaultKind.h"
#include "core/loop/ServiceStart.h"
#include <cstdio>

namespace ubisum {

namespace {

constexpr const char* kTag = "start";

// The wake mask by name, "Timer+Motion"; "none" for a start that was no wake.
void wakeNames(uint32_t mask, char* out, size_t size)
{
    struct Bit {
        WakeReason  reason;
        const char* name;
    };
    static constexpr Bit kBits[] = {
        {WakeReason::Timer, "Timer"}, {WakeReason::Motion, "Motion"}, {WakeReason::TamperA, "TamperA"},
        {WakeReason::TamperB, "TamperB"}, {WakeReason::Pmu, "Pmu"},
    };
    size_t used = 0;
    out[0] = '\0';
    for (const Bit& bit : kBits)
    {
        if ((mask & static_cast<uint32_t>(bit.reason)) == 0)
            continue;
        const int n = std::snprintf(out + used, size - used, "%s%s", used == 0 ? "" : "+", bit.name);
        if (n < 0 || static_cast<size_t>(n) >= size - used)
            break;
        used += static_cast<size_t>(n);
    }
    if (used == 0)
    {
        std::snprintf(out, size, "none");
    }
}

// Seconds with milliseconds, the way the start and the sleep lines show the
// RTC clock: the two can be set side by side to see how late a wake was.
struct Seconds {
    unsigned long long whole;
    unsigned           millis;
};

Seconds secondsOf(uint64_t us)
{
    return Seconds{static_cast<unsigned long long>(us / 1'000'000), static_cast<unsigned>((us / 1'000) % 1'000)};
}

} // namespace

CoreAssembly::CoreAssembly(CoreInfrastructure& infra, const Services& machineServices, const LoopSeams& seams,
                           const IBindingView& binding, std::span<ActivitySource* const> services)
    : infra_(infra),
      machineServices_(machineServices),
      seams_(seams),
      binding_(binding),
      services_(services),
      forcedSleepState_(infra_.memory().forcedSleep),
      startFactsReader_(infra_.platform().chip, infra_.memory().forcedSleep),
      crashGuard_(infra_.platform().crashCounter, infra_.faultSink(), forcedSleepState_),
      machine_(machineServices_),
      loopPorts_(infra_, CommandProcessorDeps{machine_, machine_, seams_.configIntake, seams_.otaIntake,
                                              machineServices_.diagnostics, infra_.faultSink()}),
      forcedPlanner_(machine_, seams_.externalPower, infra_.registry(), forcedSleepState_),
      regularPlanner_(loopPorts_.ports(), infra_.registry(), machine_, seams_.externalPower, infra_.timers()),
      loop_(EventLoopDeps{infra_.platform().wake, loopPorts_.ports(), infra_.timers(), seams_.delivery,
                          loopPorts_.commands(), machine_, infra_.registry(), forcedPlanner_, regularPlanner_,
                          infra_.platform().clock, seams_.watchdog, infra_.breadcrumb(), infra_.faultSink(),
                          seams_.radio, forcedSleepState_}),
      lastSleepCheck_(infra_.gate(), infra_.registry(), loopPorts_.ports(), infra_.timers(),
                      infra_.platform().clock)
{
}

void CoreAssembly::logStartFacts()
{
    const ImageFingerprint& i = facts_.image;
    char wake[48];
    wakeNames(facts_.wake, wake, sizeof wake);
    const Seconds rtc = secondsOf(infra_.platform().clock.nowMonotonicUs());
    machineServices_.log.info(kTag, "reason %s, wake %s, image %02x%02x%02x%02x%s, rtc %llu.%03u s",
                              resetReasonName(facts_.resetReason), wake, static_cast<unsigned>(i[0]),
                              static_cast<unsigned>(i[1]), static_cast<unsigned>(i[2]), static_cast<unsigned>(i[3]),
                              facts_.imagePendingVerify ? " waiting to be confirmed" : "", rtc.whole, rtc.millis);
}

void CoreAssembly::logBreadcrumbAtReset()
{
    const std::optional<BreadcrumbAtReset> crumb = infra_.faultRecord().breadcrumbAtReset();
    if (!crumb)
        return;
    // Written by this image from its own enumerations, so each value fits.
    machineServices_.log.warn(kTag, "hang at: event %s, state %s, movement %s, power %s",
                              eventName(static_cast<EventType>(crumb->eventType)),
                              stateName(static_cast<State>(crumb->state)),
                              movementName(static_cast<Movement>(crumb->movement)),
                              powerModeName(static_cast<PowerMode>(crumb->power)));
}

void CoreAssembly::logCrashGuard(const CrashGuardDecision& decision)
{
    const unsigned inRow = crashGuard_.faultsInRow();
    const char* thisStart = decision.faulted ? resetReasonName(facts_.resetReason) : "no fault";
    if (decision.read == CrashGuardDecision::Read::Failed)
    {
        machineServices_.log.warn(kTag,
                                  "crash guard: store NOT READABLE (error 0x%x); this start: %s; %u in a row in RAM, "
                                  "not saved; no safe mode",
                                  static_cast<unsigned>(decision.readError), thisStart, inRow);
        return;
    }
    const char* record = decision.read == CrashGuardDecision::Read::Found ? "found" : "none, from 0";
    switch (decision.write) {
        case CrashGuardDecision::Write::NotNeeded:
            machineServices_.log.info(kTag, "crash guard: %u in a row; this start: %s; record %s; nothing to save",
                                      inRow, thisStart, record);
            return;
        case CrashGuardDecision::Write::Saved:
            machineServices_.log.info(kTag, "crash guard: %u in a row; this start: %s; record %s; saved", inRow,
                                      thisStart, record);
            return;
        case CrashGuardDecision::Write::Failed:
            machineServices_.log.warn(kTag,
                                      "crash guard: %u in a row; this start: %s; record %s; SAVE FAILED %d times "
                                      "(error 0x%x), deciding by RAM",
                                      inRow, thisStart, record, CrashGuard::kWriteAttempts,
                                      static_cast<unsigned>(decision.writeError));
            return;
    }
}

SleepPlan CoreAssembly::enterSafeMode()
{
    infra_.faultSink().record(FaultKind::SafeMode, crashGuard_.faultsInRow());
    machineServices_.log.warn(kTag, "safe mode: %u faults in a row",
                              static_cast<unsigned>(crashGuard_.faultsInRow()));
    seams_.radio.forceOff();
    const uint64_t pauseUs = forcedBackoffUs(crashGuard_.safeModePauseStep());
    const SleepPlan plan = SleepPlan::safeMode(infra_.platform().clock.nowMonotonicUs() + pauseUs);
    forcedSleepState_.setMark();
    return plan;
}

bool CoreAssembly::isRecoveryPath(const LoadResult<MachineSnapshot>& snapshot) const
{
    if (facts_.kind == StartKind::ColdOrReset)
        return true;
    const bool hasPosition = snapshot.outcome() == LoadOutcome::Found && snapshot.value()->position.has_value();
    return !hasPosition;
}

std::optional<SleepPlan> CoreAssembly::start()
{
    facts_ = startFactsReader_.read();
    logStartFacts();
    infra_.faultRecord().initialize(facts_);
    logBreadcrumbAtReset();
    const CrashGuardDecision decision = crashGuard_.onStart(facts_);
    logCrashGuard(decision);
    if (decision.safeMode)
        return enterSafeMode();

    const LoadResult<MachineSnapshot> snapshot = machineServices_.snapshots.load();
    const bool recover = isRecoveryPath(snapshot);
    // A store that cannot be read has recorded its own loss with its code.
    if (snapshot.outcome() == LoadOutcome::Absent && binding_.isBound())
    {
        infra_.faultSink().record(FaultKind::SnapshotLost, kStoreRecordNotFound);
    }

    if (recover)
    {
        infra_.timers().clearOnResetPath();
        forcedSleepState_.clearMark();
    }
    const ServiceStart serviceStart{recover, facts_.wake};
    for (ActivitySource* service : services_)
    {
        service->start(serviceStart);
    }
    infra_.timers().start();
    if (recover)
    {
        infra_.faultPort().clear();
    }

    // The physical reason is kept: the machine tells it in the HELLO.
    StartInfo info;
    info.kind = recover ? StartKind::ColdOrReset : StartKind::DeepSleepWake;
    info.resetReason = facts_.resetReason;
    machine_.start(info, snapshot.value());
    if (!recover)
    {
        infra_.faultRecord().announceUrgentFaultLostInSleep();
    }
    return std::nullopt;
}

} // namespace ubisum
