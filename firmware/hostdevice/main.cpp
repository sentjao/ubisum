// The host device (FW-55): the tracker's firmware on a PC. The core and the
// protocol are assembled as app_main assembles them on the board (D1); only
// the board's seams are the PC's (PcPlatform.h, FileNvsApi, TlsTransport,
// MappedFile, HostKeys), and its sensors read the world the control port
// drives (PcWorld, PcSensors.h, ControlPort). Steps (b1), (b2) of K-126.
//
//   ubisum_host_device --server localhost:8443 --root test-tls-root.der
//                      [--keys <folder of test keys>] [--data <folder>]
//                      [--control 8090] [--control-bind 127.0.0.1] [--lives N]
//
// One life is one run of the board's app_main, from a start to a deep sleep.
// A deep sleep is a wait inside the process (K-124): the RTC_DATA memory is
// kept, the next life starts at the plan's wake time as a wake from deep
// sleep, or earlier at an armed wake source the world changed. A start of the
// process is a chip reset: RTC_DATA is new, the RTC_NOINIT memory (rtc.bin)
// and NVS (nvs/) are kept; with rtc.bin deleted it is a power on. The control
// port's reset and power off start the process again with a note of the
// reason (<data>/next-start). --lives N stops the process after N lives.
//
// TEST keys only (contracts/device/samples/protocol/v1/keys by default).
// Exit 0 after the lives asked for, 2 on a bad start.
#include "ControlPort.h"
#include "FileNvsApi.h"
#include "HostKeys.h"
#include "MappedFile.h"
#include "PcPlatform.h"
#include "PcSensors.h"
#include "PcWorld.h"
#include "TlsTransport.h"
#include "core/Services.h"
#include "core/StateMachine.h"
#include "core/UtcClock.h"
#include "core/UtcClockState.h"
#include "core/assembly/CoreAssembly.h"
#include "core/assembly/CoreInfrastructure.h"
#include "core/loop/Breadcrumb.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/ForcedSleepState.h"
#include "core/loop/ISleep.h"
#include "core/loop/StartFacts.h"
#include "core/loop/TimerTableData.h"
#include "core/numbers/BootEpoch.h"
#include "core/numbers/BootEpochState.h"
#include "core/numbers/MirroredNumberStore.h"
#include "core/numbers/NumberBlock.h"
#include "core/numbers/NumberBlockState.h"
#include "core/outbox/F1Outbox.h"
#include "core/outbox/OutboxRecordData.h"
#include "core/session/SessionCounterData.h"
#include "core/session/SessionCounters.h"
#include "esp_err.h"
#include "platform/LogCoreTrace.h"
#include "platform/NvsBindingStore.h"
#include "platform/NvsCrashCounterStore.h"
#include "platform/NvsNumberStore.h"
#include "platform/NvsRecordLifeCounter.h"
#include "platform/NvsSnapshotStore.h"
#include "platform/PsaSigner.h"
#include "platform/RtcRetainedStore.h"
#include "protocol/reply/ReplyApplier.h"
#include "protocol/reply/ReplyDelivery.h"
#include "protocol/reply/ReplyFaultCounter.h"
#include "protocol/reply/ReplyReader.h"
#include "protocol/session/BatchDesk.h"
#include "protocol/session/ExchangeDesk.h"
#include "protocol/session/Session.h"
#include "stubs/BatteryJobOwnerStub.h"
#include "stubs/CommPolicyStub.h"
#include "stubs/CommandReplyStub.h"
#include "stubs/ConfigStoreStub.h"
#include "stubs/DiagnosticsStub.h"
#include "stubs/OtaStub.h"
#include "stubs/PositioningStub.h"
#include "stubs/RadioPowerStub.h"
#include "stubs/SelfBindingStub.h"
#include <psa/crypto.h>
#include <array>
#include <cstring>
#include <memory>
#include <atomic>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

using namespace ubisum;
using namespace ubisum::hostdevice;

namespace {

constexpr const char* kTag = "main";

constexpr uint32_t kReplyTimeoutS = 30;
constexpr uint32_t kSeqBlock      = 16;
constexpr uint32_t kBatchIdBlock  = 16;

// The image's identity in its status reports.
constexpr const char* kModel     = "UB-BIKE-1";
constexpr const char* kHwRev     = "host";
constexpr const char* kFwVersion = "0.1.0+host";

// The board's RTC_NOINIT memory, one mapped file (K-124): kept by a reset,
// gone with the power. The core checks every record (magic and CRC).
struct RtcNoInit {
    OutboxRecordData   outbox;
    SessionCounterData sessionCounter;
    NumberMirrorData   numbers;
    FaultRecordData    faultRecord;
    Breadcrumb         breadcrumb;
};

// The board's RTC_DATA memory: kept through a deep sleep, new at every chip
// reset - here a process start, so it needs no file.
struct RtcData {
    TimerTableData         timerTable;
    ForcedSleepData        forcedSleep;
    RetainedMemory         retained;
    BootEpochState         bootEpoch;
    NumberBlockState       seqs;
    NumberBlockState       batchIds;
    UtcClockState          utc;
    reply::ReplyFaultState replyFaults;
};

// Deep sleep on the PC: the plan is taken, the life ends, the process waits
// (EspDeepSleep's contract otherwise: a regular plan passes the last check
// first and may be cancelled; forced and safe-mode plans never are).
class PcDeepSleep : public ISleep {
public:
    PcDeepSleep(LastSleepCheck& check, const IClock& clock, ILog& log) : check_(check), clock_(clock), log_(log) {}

    bool tryDeepSleep(const SleepPlan& plan) override
    {
        if (plan.reason() == SleepReason::Regular && !check_.closeAndCheck(plan))
            return false;
        taken = plan;
        if (const std::optional<uint64_t> wakeAt = plan.wakeAtUs())
        {
            const uint64_t now = clock_.nowMonotonicUs();
            log_.info("sleep", "deep sleep: timer in %llu s", static_cast<unsigned long long>(
                                                                  *wakeAt > now ? (*wakeAt - now) / 1'000'000 : 0));
        }
        else
        {
            log_.warn("sleep", "deep sleep: NO WAKE SOURCE, only a reset wakes the device");
        }
        return true;
    }

    std::optional<SleepPlan> taken;

private:
    LastSleepCheck& check_;
    const IClock&   clock_;
    ILog&           log_;
};

// The core's trace: the log, as on the board, and the position the loop last
// saw for the control port's state (on the loop's task).
class PcCoreTrace : public ICoreTrace {
public:
    PcCoreTrace(ILog& log, PcWorld& world) : log_(log), world_(world) {}

    void faultRecorded(FaultKind kind, uint16_t detail) override { log_.faultRecorded(kind, detail); }
    void handling(EventType eventType, State state, Movement movement, PowerMode power) override
    {
        log_.handling(eventType, state, movement, power);
        world_.updateStatus([&](PcStatus& s) {
            s.lastEvent = eventName(eventType);
            s.state = stateName(state);
            s.movement = movementName(movement);
            s.power = powerModeName(power);
            if (outbox != nullptr)
            {
                s.outbox = static_cast<unsigned>(outbox->count());
            }
        });
    }

    const F1Outbox* outbox = nullptr;

private:
    LogCoreTrace log_;
    PcWorld&     world_;
};

// The transport as the board's, its last outcome kept for the control port.
class RecordingTransport : public session::ITransport {
public:
    RecordingTransport(TlsTransport& tls, PcWorld& world) : tls_(tls), world_(world) {}

    std::optional<size_t> exchange(OpToken token, std::span<const uint8_t> request, std::span<uint8_t> reply) override
    {
        const std::optional<size_t> length = tls_.exchange(token, request, reply);
        const std::string           outcome =
            length ? "reply " + std::to_string(*length) + " B" : "failed: " + tls_.lastError();
        world_.updateStatus([&](PcStatus& s) { s.lastExchange = outcome; });
        return length;
    }

private:
    TlsTransport& tls_;
    PcWorld&      world_;
};

struct Options {
    std::string server = "localhost:8443";
    std::string root;
    std::string keys = UBISUM_TEST_KEYS_DIR;
    std::string data = "hostdevice-data";
    uint16_t    control = 8090;
    // The control port's address: 127.0.0.1, or 0.0.0.0 in a container, where
    // only the published port reaches it [Claude, FW-55 c — не обсуждено: C-30].
    std::string controlBind = "127.0.0.1";
    unsigned    lives = 0;   // 0: no end.
};

Options parse(int argc, char** argv)
{
    Options o;
    for (int i = 1; i + 1 < argc; i += 2)
    {
        const std::string name = argv[i];
        const std::string value = argv[i + 1];
        if (name == "--server")
            o.server = value;
        else if (name == "--root")
            o.root = value;
        else if (name == "--keys")
            o.keys = value;
        else if (name == "--data")
            o.data = value;
        else if (name == "--control")
            o.control = static_cast<uint16_t>(std::stoul(value));
        else if (name == "--control-bind")
            o.controlBind = value;
        else if (name == "--lives")
            o.lives = static_cast<unsigned>(std::stoul(value));
        else
            throw std::runtime_error("unknown option " + name);
    }
    if (o.root.empty())
        throw std::runtime_error("--root <the server's TLS root, DER> is required");
    return o;
}

std::vector<uint8_t> readBytes(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("cannot read " + path);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// What outlives a life: the PC's side of the board.
struct Board {
    StderrLog          log;
    SteadyClock        clock;
    PcChipStartReasons chip;
    PcTaskIdentity     tasks;
    PcRandomSource     random;
    PcWatchdog         watchdog;
    RtcNoInit&         noInit;
    RtcData            rtc;
    TlsTransport&      transport;
    envelope::Kid      deviceKid;
    PsaSigner&         signer;
    envelope::ICloudKeyStore& cloudKeys;
    PcWorld&           world;
    unsigned           life = 0;
    // The memory as it was when the chip went to sleep: the life's objects
    // are destroyed after it (on the board nothing runs then), and what their
    // destructors write must not reach the next life.
    std::unique_ptr<RtcNoInit> sleptNoInit = std::make_unique<RtcNoInit>();
    RtcData                    sleptRtc;
};

// The chip is asleep: the memory is kept as it is now, and the log is quiet
// while the life's objects are destroyed.
void freeze(Board& b)
{
    std::memcpy(b.sleptNoInit.get(), &b.noInit, sizeof(RtcNoInit));
    b.sleptRtc = b.rtc;
    b.log.muted = true;
}

void thaw(Board& b)
{
    std::memcpy(&b.noInit, b.sleptNoInit.get(), sizeof(RtcNoInit));
    b.rtc = b.sleptRtc;
    b.log.muted = false;
}

// One life: app_main from the start to the deep sleep, in its order. Returns
// the sleep's plan.
SleepPlan live(Board& b)
{
    ILog&           log = b.log;
    const esp_err_t nvsStatus = ESP_OK;

    PcWakeSignal         wake{b.clock};
    PcGateSync           gateSync;
    NvsRecordLifeCounter recordLives{nvsStatus, log};
    NvsNumberStore       nvsNumbers{nvsStatus, log};
    NvsCrashCounterStore crashCounter{nvsStatus, log};
    PcCoreTrace          trace{log, b.world};

    // The numbers in NVS and in RTC memory, the larger copy winning (K-118).
    MirroredNumberStore numbers{nvsNumbers, b.noInit.numbers, log};
    numbers.start();

    // The start counter: counted before anything is numbered.
    BootEpoch bootEpoch{numbers, b.rtc.bootEpoch, log};
    bootEpoch.start(b.chip.resetReason());
    if (const std::optional<uint32_t> epoch = bootEpoch.value())
    {
        log.info(kTag, "boot_epoch %u", static_cast<unsigned>(*epoch));
    }

    PcLock registryLock;
    PcLock timersLock;
    PcLock timerPortLock;
    PcLock portLocks[8];
    PcLock faultRecordSection;

    CoreInfrastructure infra{
        CorePlatform{b.clock, wake, gateSync, b.tasks, recordLives, b.random, b.chip, crashCounter, trace},
        CoreMemory{b.rtc.timerTable, b.rtc.forcedSleep, b.noInit.faultRecord, b.noInit.breadcrumb},
        CoreLocks{registryLock, timersLock, timerPortLock, portLocks[0], portLocks[1], portLocks[2], portLocks[3],
                  portLocks[4], portLocks[5], portLocks[6], portLocks[7], faultRecordSection}};

    // The sensors report into this life's ports from now on.
    b.world.attach(PcPorts{infra.motionPort(), infra.tamperPort(), infra.powerPort()});

    // The services: the board's stubs and stores, as in app_main.
    NvsBindingStore     bindingStore{nvsStatus, log};
    PcLock              bindingLock;
    SelfBindingStub     binding{infra.activityDeps(), bindingLock, infra.bindingPort(), bindingStore, log};
    PcLock              batteryJobLock;
    BatteryJobOwnerStub batteryJob{infra.activityDeps(), batteryJobLock};
    PcPower             power{b.world};
    RadioPowerStub      radio{b.watchdog};

    NvsSnapshotStore snapshots{nvsStatus, log, infra.faultSink()};
    RtcRetainedStore retainedStore{b.rtc.retained};
    NumberBlock      seqs{NumberKind::SeqIssuedUpTo, kSeqBlock, numbers, b.rtc.seqs, log};
    NumberBlock      batchIds{NumberKind::BatchIdIssuedUpTo, kBatchIdBlock, numbers, b.rtc.batchIds, log};
    seqs.start();
    batchIds.start();
    UtcClock utc{b.clock, b.rtc.utc};
    F1Outbox outbox{b.noInit.outbox, seqs, bootEpoch, b.clock, utc, log};
    outbox.start();
    trace.outbox = &outbox;
    SessionCounters sessionCounters{b.noInit.sessionCounter, log};
    sessionCounters.start();
    PcMotionSensor    sensor{b.world, log};
    PcWakeSignal      keySearchBell{b.clock};
    PcLock            keySearchLock;
    PcKeySearch       keySearch{infra.activityDeps(), keySearchLock, infra.keySearchPort(), b.world, keySearchBell};
    PcTamperMonitor   tamper{b.world};
    PositioningStub   positioning{log};
    CommandReplyStub  reply{log};
    OtaStub           ota{log};
    ConfigStoreStub   config;
    DiagnosticsStub   diagnostics{log};
    CommPolicyStub    policy;

    // The server's reply, read and applied by a line of the loop's pass.
    reply::ReplyFaultCounter replyFaultCounter{b.rtc.replyFaults};
    reply::ReplyReader       replyReader{b.cloudKeys};
    reply::ReplyApplier      replyApplier{utc, outbox, infra.faultRecord(), replyFaultCounter, log};
    reply::ReplyDelivery     replies{replyReader, replyApplier, wake};

    // The session's batches: built on the loop, signed with the TEST device key.
    const batch::DeviceIdentity  image{kModel, kHwRev, kFwVersion, std::nullopt};
    const session::BatchDeskDeps batchDeps{outbox,    infra.faultRecord(), batchIds, bootEpoch, b.clock, utc,
                                           replyFaultCounter, b.signer, wake,   log};
    session::BatchDesk           batches{batchDeps, b.deviceKid, image};
    session::ExchangeDesk        delivery{batches, replies};

    // The session: its thread exchanges the batches; the loop builds them and
    // applies the replies.
    RecordingTransport transport{b.transport, b.world};
    PcWakeSignal     sessionBell{b.clock};
    PcLock           sessionLock;
    session::Session session{infra.activityDeps(), sessionLock,
                             session::SessionDeps{batches, replies, transport, sessionCounters, infra.timers(),
                                                  sessionBell, b.clock, log}};
    batches.bindSessionBell(sessionBell);
    replies.bindSessionBell(sessionBell);
    outbox.bindSessionTimer(infra.timers());

    infra.timers().bindOwner(ServiceTimer::BatteryCheck, batteryJob, batteryJob);
    infra.timers().bindOwner(ServiceTimer::SessionRetry, session, session);

    const Services services{b.clock, log,         infra.timers(), snapshots,   retainedStore, outbox,
                            sensor,  keySearch,   tamper,         positioning, reply,         ota,
                            config,  power,       diagnostics,    policy,      infra.faultRecord(),
                            infra.faultSink()};

    std::array<ActivitySource*, 4> startOrder{&batteryJob, &session, &keySearch, &binding};
    CoreAssembly core{infra, services, LoopSeams{power, b.watchdog, radio, delivery, config, ota}, binding,
                      startOrder};
    PcDeepSleep  sleep{core.lastSleepCheck(), b.clock, log};
    batches.bindCommandSeq(core.machine());

    // The services' tasks; declared after everything they use: they stop first.
    ServiceThread sessionThread{[&] { session.serve(); }, sessionBell};
    ServiceThread keySearchThread{[&] { keySearch.serve(); }, keySearchBell};
    b.world.updateStatus([&](PcStatus& s) {
        s.life = b.life;
        s.bootEpoch = bootEpoch.value().value_or(0);
    });

    if (const std::optional<SleepPlan> safeMode = core.start())
    {
        sleep.tryDeepSleep(*safeMode);
        b.world.fallAsleep(*safeMode);
        freeze(b);
        return *sleep.taken;
    }
    numbers.reportFailures(infra.faultSink());

    for (;;)
    {
        const SleepPlan plan = core.loop().runUntilSleep();
        if (sleep.tryDeepSleep(plan))
        {
            log.info(kTag, "asleep in %s/%s/%s: outbox %s, failed exchanges in a row %u, time %s",
                     stateName(core.machine().state()), movementName(core.machine().movement()),
                     powerModeName(core.machine().powerMode()), outbox.isEmpty() ? "empty" : "NOT empty",
                     static_cast<unsigned>(sessionCounters.failedOnNetworkInARow()),
                     utc.now() ? "from the server" : "unknown");
            b.world.updateStatus([&](PcStatus& s) {
                s.state = stateName(core.machine().state());
                s.movement = movementName(core.machine().movement());
                s.power = powerModeName(core.machine().powerMode());
                s.outbox = static_cast<unsigned>(outbox.count());
            });
            b.world.fallAsleep(plan);
            freeze(b);
            return plan;
        }
    }
}

// The program's own arguments: a reset or a power off starts it again with them.
char** programArgs = nullptr;

// A reset or a power off from the control port: the reason in a note for the
// next start, then the process starts again in place (on Linux the same
// process id, as a container expects). Does not return.
[[noreturn]] void restart(const std::string& data, const std::string& reason)
{
    {
        std::ofstream note(data + "/next-start", std::ios::trunc);
        note << reason;
    }
    std::fprintf(stderr, "I main: %s: starting again\n", reason.c_str());
    std::fflush(stderr);
    std::fflush(stdout);
#ifdef _WIN32
    _execv(programArgs[0], programArgs);
#else
    // The running program itself, whatever argv[0] says (a name found on PATH).
    execv("/proc/self/exe", programArgs);
#endif
    std::fprintf(stderr, "E main: the restart failed\n");
    std::_Exit(3);
}

// The start's reason from the note of the last process, which is then gone;
// without one, a process start is a software reset, or a power on when
// rtc.bin is not there.
ResetReason startReason(const std::string& data, bool rtcExisted, bool& powerOff)
{
    powerOff = false;
    const std::string notePath = data + "/next-start";
    std::string       reason;
    {
        std::ifstream note(notePath);
        if (!note)
            return rtcExisted ? ResetReason::Software : ResetReason::PowerOn;
        note >> reason;
    }
    std::filesystem::remove(notePath);
    if (reason == "power-off")
    {
        powerOff = true;
        return ResetReason::PowerOn;
    }
    if (reason == "panic")
        return ResetReason::Panic;
    if (reason == "watchdog")
        return ResetReason::Watchdog;
    if (reason == "brownout")
        return ResetReason::Brownout;
    return ResetReason::Software;
}

int run(const Options& o)
{
    if (psa_crypto_init() != PSA_SUCCESS)
        throw std::runtime_error("PSA does not start");
    std::filesystem::create_directories(o.data);
    setNvsFolder(o.data + "/nvs");
    const size_t      colon = o.server.rfind(':');
    const std::string host = o.server.substr(0, colon);
    const auto        port = static_cast<uint16_t>(std::stoi(o.server.substr(colon + 1)));

    const std::string rtcPath = o.data + "/rtc.bin";
    const bool        rtcExisted = std::filesystem::exists(rtcPath);
    bool              powerOff = false;
    const ResetReason reason = startReason(o.data, rtcExisted, powerOff);
    MappedFile        rtcFile(rtcPath, sizeof(RtcNoInit));
    if (powerOff)
    {
        // The power was off: the memory holds nothing the core would believe.
        std::memset(rtcFile.data(), 0, sizeof(RtcNoInit));
    }

    HostKey           deviceKey = HostKey::devicePrivate(o.keys + "/test-device.private.pem");
    PsaSigner         signer(deviceKey.id());
    HostCloudKeyStore cloudKeys(kidFromFile(o.keys + "/test-cloud.kid"),
                                HostKey::cloudPublic(o.keys + "/test-cloud.public.der"));
    TlsTransport      transport(host, port, readBytes(o.root), kReplyTimeoutS);
    PcWorld           world;
    ControlPort       control(o.controlBind, o.control, world, [&](const std::string& why) { restart(o.data, why); });

    Board b{{}, {}, {}, {}, {}, {}, *static_cast<RtcNoInit*>(rtcFile.data()), RtcData{}, transport,
            kidFromFile(o.keys + "/test-device.kid"), signer, cloudKeys, world, 0,
            std::make_unique<RtcNoInit>(), RtcData{}};
    b.chip.reset = reason;
    b.chip.wake  = 0;

    for (b.life = 1;; ++b.life)
    {
        live(b);
        thaw(b);
        if (o.lives != 0 && b.life >= o.lives)
            return 0;
        // The deep sleep: until the plan's timer or an armed wake source; a
        // reset or a power off ends the process meanwhile.
        b.chip.wake  = world.sleepUntilWake();
        b.chip.reset = ResetReason::DeepSleepWake;
    }
}

} // namespace

int main(int argc, char** argv)
{
    try
    {
        programArgs = argv;
        return run(parse(argc, argv));
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "host device: %s\n", error.what());
        return 2;
    }
}
