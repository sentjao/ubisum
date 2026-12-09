// The composition root: builds the platform, the stubs and the core, and runs
// the device's life -- work until there is nothing to do, sleep, wake.
//
// The start order of the core lives in one place, CoreAssembly::start(), and
// the host tests go through it too. Here only what the host cannot do: open
// NVS, place the memory that outlives a boot, enable light sleep, sleep.
#include "core/StateMachine.h"
#include "core/UtcClock.h"
#include "core/UtcClockState.h"
#include "core/assembly/CoreAssembly.h"
#include "core/assembly/CoreInfrastructure.h"
#include "core/loop/Breadcrumb.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/TimerTableData.h"
#include "core/numbers/BootEpoch.h"
#include "core/numbers/MirroredNumberStore.h"
#include "core/numbers/BootEpochState.h"
#include "core/numbers/NumberBlock.h"
#include "core/numbers/NumberBlockState.h"
#include "core/outbox/F1Outbox.h"
#include "core/outbox/OutboxRecordData.h"
#include "core/session/SessionCounterData.h"
#include "core/session/SessionCounters.h"
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "platform/DeviceIdentity.h"
#include "platform/EspChipStartReasons.h"
#include "platform/EspClock.h"
#include "platform/EspCriticalSection.h"
#include "platform/EspDeepSleep.h"
#include "platform/EspGateSync.h"
#include "platform/EspLog.h"
#include "platform/EspMutex.h"
#include "platform/EspPortLock.h"
#include "platform/EspRandomSource.h"
#include "platform/EspTaskIdentity.h"
#include "platform/EspWakeSignal.h"
#include "platform/EspWatchdog.h"
#include "platform/LogCoreTrace.h"
#include "platform/NvsBindingStore.h"
#include "platform/NvsCloudKeyStore.h"
#include "platform/NvsCrashCounterStore.h"
#include "platform/NvsNumberStore.h"
#include "platform/NvsRecordLifeCounter.h"
#include "platform/NvsSnapshotStore.h"
#include "platform/PlatformLine.h"
#include "platform/PsaSigner.h"
#include "platform/RtcRetainedStore.h"
#include "platform/TrustPartition.h"
#include "protocol/reply/ReplyApplier.h"
#include "protocol/reply/ReplyDelivery.h"
#include "protocol/reply/ReplyFaultCounter.h"
#include "protocol/reply/ReplyReader.h"
#include "protocol/session/BatchDesk.h"
#include "protocol/session/ExchangeDesk.h"
#include "protocol/session/Session.h"
#include "sdkconfig.h"
#include "stubs/BatteryJobOwnerStub.h"
#include "stubs/CommPolicyStub.h"
#include "stubs/CommandReplyStub.h"
#include "stubs/ConfigStoreStub.h"
#include "stubs/DiagnosticsStub.h"
#include "stubs/KeySearchStub.h"
#include "stubs/MotionSensorStub.h"
#include "stubs/OtaStub.h"
#include "stubs/PositioningStub.h"
#include "stubs/PowerStatusStub.h"
#include "stubs/RadioPowerStub.h"
#include "stubs/SelfBindingStub.h"
#if CONFIG_UBISUM_DEV_TRANSPORT
#include "stubs/NoNetworkTransport.h"
#endif

// The modem is the product's only transport (K-121, FW-76): a development
// stand-in never reaches a pilot image, and none is built without one.
#if CONFIG_UBISUM_PILOT && CONFIG_UBISUM_DEV_TRANSPORT
#error "a pilot build with a development transport: turn off UBISUM_DEV_TRANSPORT"
#endif
#if !CONFIG_UBISUM_DEV_TRANSPORT
#error "no transport: the modem transport (FW-76) is not written yet"
#endif
#include "stubs/TamperMonitorStub.h"
#include <array>
#include <atomic>
#include <cstdlib>
#include <new>
#include <optional>

using namespace ubisum;

namespace {

constexpr const char* kTag = "main";

// Memory left as it is by the start: the bytes of the last life, or garbage
// after a power loss. The object's own initializers would never run here, so
// it is a block of bytes seen as the object; the core checks it (magic and
// CRC) before it believes a byte.
template <typename T>
struct UninitializedStorage {
    alignas(T) unsigned char bytes[sizeof(T)];
    T& object() { return *std::launder(reinterpret_cast<T*>(bytes)); }
};

// RTC memory: kept through deep sleep, initialized again on any other start.
RTC_DATA_ATTR TimerTableData  timerTable;
RTC_DATA_ATTR ForcedSleepData forcedSleep;
RTC_DATA_ATTR RetainedMemory  retained;
RTC_DATA_ATTR BootEpochState  bootEpochState;
RTC_DATA_ATTR NumberBlockState seqState;
RTC_DATA_ATTR NumberBlockState batchIdState;
RTC_DATA_ATTR UtcClockState    utcState;
RTC_DATA_ATTR reply::ReplyFaultState replyFaults;

// RTC memory that no start initializes: the fault record survives a reset.
RTC_NOINIT_ATTR UninitializedStorage<FaultRecordData> faultRecord;
RTC_NOINIT_ATTR UninitializedStorage<Breadcrumb>      breadcrumb;
// The F1 outbox: unsent items survive every reset but a power loss.
RTC_NOINIT_ATTR UninitializedStorage<OutboxRecordData> outboxRecord;
// The session's failed exchanges in a row: the retry keeps its step through a reset.
RTC_NOINIT_ATTR UninitializedStorage<SessionCounterData> sessionCounterRecord;
// The numbers' second copy: an unreadable NVS record does not stop the numbering.
RTC_NOINIT_ATTR UninitializedStorage<NumberMirrorData> numberMirror;

// The image's identity in its status reports.
constexpr const char* kModel = "UB-BIKE-1";
constexpr const char* kHwRev = "lilygo-t-sim7080g";

// The numbers' blocks.
constexpr uint32_t kSeqBlock     = 16;
constexpr uint32_t kBatchIdBlock = 16;

// While the loop waits, the chip sleeps lightly between ticks.
void enableAutomaticLightSleep(ILog& log)
{
    esp_pm_config_t config = {};
    config.max_freq_mhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ;
    config.min_freq_mhz = CONFIG_XTAL_FREQ;
    config.light_sleep_enable = true;
    const esp_err_t err = esp_pm_configure(&config);
    if (err == ESP_OK)
    {
        log.info(kTag, "light sleep enabled while the loop waits (cpu %d..%d MHz)", config.min_freq_mhz,
                 config.max_freq_mhz);
        return;
    }
    log.warn(kTag, "light sleep not enabled: %s", esp_err_to_name(err));
}

// The session's task (K-120). It exists before the session, which needs its doorbell,
// and serves only once main has published both - before anything can ring.
constexpr uint32_t kSessionStackBytes = 6144;
std::atomic<session::Session*> servedSession{nullptr};
std::atomic<IWakeSignal*>      servedBell{nullptr};

void sessionTask(void*)
{
    for (;;)
    {
        session::Session* const session = servedSession.load();
        IWakeSignal* const      bell    = servedBell.load();
        if (session == nullptr || bell == nullptr)
        {
            ulTaskNotifyTakeIndexed(EspWakeSignal::kNotifyIndex, pdTRUE, portMAX_DELAY);
            continue;
        }
        session->serve();
        // The size is a first guess until measured on the board (K-120).
        ESP_LOGI(kTag, "session task: %u B of stack never used",
                 static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
        bell->waitUntil(std::nullopt);
    }
}

// With the loop's priority, on the loop's core. Without it nothing is ever
// sent: a start that cannot create it stops.
TaskHandle_t startSessionTask()
{
    TaskHandle_t task = nullptr;
    if (xTaskCreatePinnedToCore(sessionTask, "session", kSessionStackBytes, nullptr, uxTaskPriorityGet(nullptr), &task,
                                xPortGetCoreID()) != pdPASS)
    {
        abort();
    }
    return task;
}

} // namespace

extern "C" void app_main()
{
    static EspLog log;

    // Opened once and never erased: a store that cannot be read is reported,
    // not wiped -- wiping would forget the binding and repeat numbers the
    // server already has. Every store in NVS gets this result.
    const esp_err_t nvsStatus = nvs_flash_init();
    logPlatformLine(log, nvsStatus);

    // Who the device is, created at the first start while the radio is off;
    // the kid and the public key go to the log, for the server's registry.
    // The cloud's key, from the partition written at production.
    static DeviceIdentity identity{nvsStatus, log};
    identity.establish();
    static NvsCloudKeyStore cloudKeys{TrustPartition::mount(), log};
    cloudKeys.load();

    // The platform. Everything is built here, on the main task: it is the
    // loop task, and the doorbell, the gate and the timer service remember
    // the task that builds them.
    static EspClock             clock;
    static EspWakeSignal        wake{clock};
    static EspGateSync          gateSync;
    static EspTaskIdentity      tasks;
    static NvsRecordLifeCounter recordLives{nvsStatus, log};
    static EspRandomSource      random;
    static EspChipStartReasons  chip;
    static NvsNumberStore       nvsNumbers{nvsStatus, log};
    static NvsCrashCounterStore crashCounter{nvsStatus, log};
    static LogCoreTrace         trace{log};
    static EspWatchdog          watchdog{log};

    // The numbers in NVS and in RTC memory, the larger copy winning.
    static MirroredNumberStore numbers{nvsNumbers, numberMirror.object(), log};
    numbers.start();

    // The start counter: counted before anything is numbered, and before the
    // core's start can take the safe-mode branch.
    static BootEpoch bootEpoch{numbers, bootEpochState, log};
    bootEpoch.start(chip.resetReason());
    if (const std::optional<uint32_t> epoch = bootEpoch.value())
    {
        log.info(kTag, "boot_epoch %u", static_cast<unsigned>(*epoch));
    }

    static EspMutex           registryLock{"registry"};
    static EspMutex           timersLock{"timers"};
    static EspPortLock        timerPortLock;
    static EspPortLock        portLocks[8];
    static EspCriticalSection faultRecordSection;

    // The lower layer of the core.
    static CoreInfrastructure infra{
        CorePlatform{clock, wake, gateSync, tasks, recordLives, random, chip, crashCounter, trace},
        CoreMemory{timerTable, forcedSleep, faultRecord.object(), breadcrumb.object()},
        CoreLocks{registryLock, timersLock, timerPortLock, portLocks[0], portLocks[1], portLocks[2], portLocks[3],
                  portLocks[4], portLocks[5], portLocks[6], portLocks[7], faultRecordSection}};

    // The services, built on it. For now all of them are stubs but the stores.
    static NvsBindingStore       bindingStore{nvsStatus, log};
    static EspMutex              bindingLock{"binding"};
    static SelfBindingStub       binding{infra.activityDeps(), bindingLock, infra.bindingPort(), bindingStore, log};
    static EspMutex              batteryJobLock{"battery job"};
    static BatteryJobOwnerStub   batteryJob{infra.activityDeps(), batteryJobLock};
    static PowerStatusStub       power;
    static RadioPowerStub        radio{watchdog};

    static NvsSnapshotStore  snapshots{nvsStatus, log, infra.faultSink()};
    static RtcRetainedStore  retainedStore{retained};
    static NumberBlock seqs{NumberKind::SeqIssuedUpTo, kSeqBlock, numbers, seqState, log};
    static NumberBlock batchIds{NumberKind::BatchIdIssuedUpTo, kBatchIdBlock, numbers, batchIdState, log};
    seqs.start();
    batchIds.start();
    static UtcClock utc{clock, utcState};
    static F1Outbox outbox{outboxRecord.object(), seqs, bootEpoch, clock, utc, log};
    outbox.start();
    static SessionCounters sessionCounters{sessionCounterRecord.object(), log};
    sessionCounters.start();
    static MotionSensorStub  sensor{log};
    static KeySearchStub     keySearch{log};
    static TamperMonitorStub tamper{log};
    static PositioningStub   positioning{log};
    static CommandReplyStub  reply{log};
    static OtaStub           ota{log};
    static ConfigStoreStub   config;
    static DiagnosticsStub   diagnostics{log};
    static CommPolicyStub    policy;

    // The server's reply: read and applied by a line of the loop's pass.
    static reply::ReplyFaultCounter replyFaultCounter{replyFaults};
    static reply::ReplyReader       replyReader{cloudKeys};
    static reply::ReplyApplier      replyApplier{utc, outbox, infra.faultRecord(), replyFaultCounter, log};
    static reply::ReplyDelivery     replies{replyReader, replyApplier, wake};

    // The session's batches: built on the loop, signed with the device key.
    static PsaSigner                     signer{DeviceIdentity::kDeviceKeyId};
    static const batch::DeviceIdentity   image{kModel, kHwRev, esp_app_get_description()->version, std::nullopt};
    static const session::BatchDeskDeps  batchDeps{outbox, infra.faultRecord(), batchIds, bootEpoch, clock, utc,
                                                   replyFaultCounter, signer, wake, log};
    static session::BatchDesk            batches{batchDeps,
                                                 identity.isReady() ? std::optional(identity.deviceId()) : std::nullopt,
                                                 image};
    static session::ExchangeDesk         delivery{batches, replies};

    // The session: its own task exchanges the batches; the loop builds them
    // and applies the replies.
    static NoNetworkTransport transport{log};
    static EspWakeSignal      sessionBell{clock, startSessionTask()};
    static EspMutex           sessionLock{"session"};
    static session::Session   session{infra.activityDeps(), sessionLock,
                                      session::SessionDeps{batches, replies, transport, sessionCounters, infra.timers(),
                                                           outbox, sessionBell, clock, log}};
    batches.bindSessionBell(sessionBell);
    replies.bindSessionBell(sessionBell);
    outbox.bindSessionBell(sessionBell);
    outbox.bindSessionTimer(infra.timers());
    servedBell.store(&sessionBell);
    servedSession.store(&session);

    infra.timers().bindOwner(ServiceTimer::BatteryCheck, batteryJob, batteryJob);
    infra.timers().bindOwner(ServiceTimer::SessionRetry, session, session);

    static const Services services{clock,  log,         infra.timers(), snapshots,   retainedStore, outbox,
                                   sensor, keySearch,   tamper,         positioning, reply,         ota,
                                   config, power,       diagnostics,    policy,      infra.faultRecord(),
                                   infra.faultSink()};

    // The upper layer: the machine and the loop. The services start in this
    // order.
    static std::array<ActivitySource*, 3> startOrder{&batteryJob, &session, &binding};
    static CoreAssembly core{infra, services, LoopSeams{power, watchdog, radio, delivery, config, ota}, binding,
                             startOrder};
    static EspDeepSleep sleep{core.lastSleepCheck(), clock, log};
    batches.bindCommandSeq(core.machine());

    // A plan back from the start is safe mode: sleep at once. A safe-mode
    // sleep never returns.
    if (const std::optional<SleepPlan> safeMode = core.start())
    {
        sleep.tryDeepSleep(*safeMode);
    }
    // The fault record is ready only after the core's start.
    numbers.reportFailures(infra.faultSink());

    // Only now: light sleep changes the wake-up causes, which the start has
    // already read.
    enableAutomaticLightSleep(log);

    for (;;)
    {
        const SleepPlan plan = core.loop().runUntilSleep();
        sleep.tryDeepSleep(plan);   // A regular sleep may be cancelled; then the loop runs on.
    }
}
