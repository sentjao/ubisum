// The host device (FW-55): the tracker's firmware on a PC. The core and the
// protocol are assembled as app_main assembles them on the board (D1); only
// the board's seams are the PC's (PcPlatform.h, FileNvsApi, TlsTransport,
// MappedFile, HostKeys). Step (b1) of K-126.
//
//   ubisum_host_device --server localhost:8443 --root test-tls-root.der
//                      [--keys <folder of test keys>] [--data <folder>]
//                      [--lives N]
//
// One life is one run of the board's app_main, from a start to a deep sleep.
// A deep sleep is a wait inside the process (K-124): the RTC_DATA memory is
// kept, the next life starts at the plan's wake time as a wake from deep
// sleep. A start of the process is a chip reset: RTC_DATA is new, the
// RTC_NOINIT memory (rtc.bin) and NVS (nvs/) are kept; with rtc.bin deleted
// it is a power on. --lives N stops the process after N lives (for our runs).
//
// TEST keys only (contracts/device/samples/protocol/v1/keys by default).
// Exit 0 after the lives asked for, 2 on a bad start.
#include "FileNvsApi.h"
#include "HostKeys.h"
#include "MappedFile.h"
#include "PcPlatform.h"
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
#include "stubs/KeySearchStub.h"
#include "stubs/MotionSensorStub.h"
#include "stubs/OtaStub.h"
#include "stubs/PositioningStub.h"
#include "stubs/PowerStatusStub.h"
#include "stubs/RadioPowerStub.h"
#include "stubs/SelfBindingStub.h"
#include "stubs/TamperMonitorStub.h"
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

// The session's task: a thread, as on the board (K-117, K-120). It serves
// whenever its doorbell rings and stops when the life ends.
class SessionThread {
public:
    SessionThread(session::Session& session, IWakeSignal& bell)
        : bell_(bell), thread_([this, &session] {
              while (!stop_.load())
              {
                  session.serve();
                  bell_.waitUntil(std::nullopt);
              }
          })
    {
    }

    ~SessionThread()
    {
        stop_.store(true);
        bell_.ring();
        thread_.join();
    }

    SessionThread(const SessionThread&) = delete;
    SessionThread& operator=(const SessionThread&) = delete;

private:
    IWakeSignal&      bell_;
    std::atomic<bool> stop_{false};
    std::thread       thread_;
};

struct Options {
    std::string server = "localhost:8443";
    std::string root;
    std::string keys = UBISUM_TEST_KEYS_DIR;
    std::string data = "hostdevice-data";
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
    LogCoreTrace         trace{log};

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

    // The services: the board's stubs and stores, as in app_main.
    NvsBindingStore     bindingStore{nvsStatus, log};
    PcLock              bindingLock;
    SelfBindingStub     binding{infra.activityDeps(), bindingLock, infra.bindingPort(), bindingStore, log};
    PcLock              batteryJobLock;
    BatteryJobOwnerStub batteryJob{infra.activityDeps(), batteryJobLock};
    PowerStatusStub     power;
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
    SessionCounters sessionCounters{b.noInit.sessionCounter, log};
    sessionCounters.start();
    MotionSensorStub  sensor{log};
    KeySearchStub     keySearch{log};
    TamperMonitorStub tamper{log};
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
    PcWakeSignal     sessionBell{b.clock};
    PcLock           sessionLock;
    session::Session session{infra.activityDeps(), sessionLock,
                             session::SessionDeps{batches, replies, b.transport, sessionCounters, infra.timers(),
                                                  outbox, sessionBell, b.clock, log}};
    batches.bindSessionBell(sessionBell);
    replies.bindSessionBell(sessionBell);
    outbox.bindSessionBell(sessionBell);
    outbox.bindSessionTimer(infra.timers());

    infra.timers().bindOwner(ServiceTimer::BatteryCheck, batteryJob, batteryJob);
    infra.timers().bindOwner(ServiceTimer::SessionRetry, session, session);

    const Services services{b.clock, log,         infra.timers(), snapshots,   retainedStore, outbox,
                            sensor,  keySearch,   tamper,         positioning, reply,         ota,
                            config,  power,       diagnostics,    policy,      infra.faultRecord(),
                            infra.faultSink()};

    std::array<ActivitySource*, 3> startOrder{&batteryJob, &session, &binding};
    CoreAssembly core{infra, services, LoopSeams{power, b.watchdog, radio, delivery, config, ota}, binding,
                      startOrder};
    PcDeepSleep  sleep{core.lastSleepCheck(), b.clock, log};
    batches.bindCommandSeq(core.machine());

    // Declared after everything it uses: it stops first.
    SessionThread sessionThread{session, sessionBell};

    if (const std::optional<SleepPlan> safeMode = core.start())
    {
        sleep.tryDeepSleep(*safeMode);
        freeze(b);
        return *sleep.taken;
    }
    numbers.reportFailures(infra.faultSink());

    for (;;)
    {
        const SleepPlan plan = core.loop().runUntilSleep();
        if (sleep.tryDeepSleep(plan))
        {
            log.info(kTag, "asleep: outbox %s, failed exchanges in a row %u, time %s",
                     outbox.isEmpty() ? "empty" : "NOT empty",
                     static_cast<unsigned>(sessionCounters.failedOnNetworkInARow()),
                     utc.now() ? "from the server" : "unknown");
            freeze(b);
            return plan;
        }
    }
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
    const bool        poweredOn = !std::filesystem::exists(rtcPath);
    MappedFile        rtcFile(rtcPath, sizeof(RtcNoInit));

    HostKey           deviceKey = HostKey::devicePrivate(o.keys + "/test-device.private.pem");
    PsaSigner         signer(deviceKey.id());
    HostCloudKeyStore cloudKeys(kidFromFile(o.keys + "/test-cloud.kid"),
                                HostKey::cloudPublic(o.keys + "/test-cloud.public.der"));
    TlsTransport      transport(host, port, readBytes(o.root), kReplyTimeoutS);

    Board b{{}, {}, {}, {}, {}, {}, *static_cast<RtcNoInit*>(rtcFile.data()), RtcData{}, transport,
            kidFromFile(o.keys + "/test-device.kid"), signer, cloudKeys};
    // A process start is a chip reset; with rtc.bin gone, the power was off.
    b.chip.reset = poweredOn ? ResetReason::PowerOn : ResetReason::Software;
    b.chip.wake  = 0;

    for (unsigned life = 1;; ++life)
    {
        const SleepPlan plan = live(b);
        thaw(b);
        if (o.lives != 0 && life >= o.lives)
            return 0;
        // The deep sleep: until the plan's timer; without one only a reset
        // wakes the device, and on the PC that is a new process.
        if (const std::optional<uint64_t> wakeAt = plan.wakeAtUs())
        {
            const uint64_t now = b.clock.nowMonotonicUs();
            if (*wakeAt > now)
                std::this_thread::sleep_for(std::chrono::microseconds(*wakeAt - now));
        }
        else
        {
            for (;;)
                std::this_thread::sleep_for(std::chrono::hours(24));
        }
        b.chip.reset = ResetReason::DeepSleepWake;
        b.chip.wake  = static_cast<uint32_t>(WakeReason::Timer);
    }
}

} // namespace

int main(int argc, char** argv)
{
    try
    {
        return run(parse(argc, argv));
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "host device: %s\n", error.what());
        return 2;
    }
}
