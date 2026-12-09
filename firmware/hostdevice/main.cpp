// The host device (FW-55), step (a) of K-126: one start of the tracker on a
// PC - its numbers, start counter, outbox and session counter where the board
// keeps them (NVS and RTC memory, here two files), HELLO and a HEARTBEAT, one
// session over TLS as the modem's, then the end. Run it again: a reset; delete
// rtc.bin first: a power off.
//
//   ubisum_host_device --server localhost:8443 --root test-tls-root.der
//                      [--keys <folder of test keys>] [--data <folder>]
//
// TEST keys only (contracts/device/samples/protocol/v1/keys by default).
// Exit 0 when the outbox emptied, 1 otherwise, 2 on a bad start.
#include "FileNumberStore.h"
#include "HostKeys.h"
#include "MappedFile.h"
#include "TlsTransport.h"
#include "commands/FakeCommandIntake.h"
#include "core/ILog.h"
#include "core/UtcClock.h"
#include "core/numbers/BootEpoch.h"
#include "core/numbers/BootEpochState.h"
#include "core/numbers/MirroredNumberStore.h"
#include "core/numbers/NumberBlock.h"
#include "core/numbers/NumberBlockState.h"
#include "core/outbox/F1Outbox.h"
#include "core/outbox/OutboxRecordData.h"
#include "core/session/SessionCounters.h"
#include "loop/ActivityRig.h"
#include "loop/FakeWakeSignal.h"
#include "loop/HostLock.h"
#include "platform/PsaSigner.h"
#include "protocol/reply/ReplyApplier.h"
#include "protocol/reply/ReplyDelivery.h"
#include "protocol/reply/ReplyReader.h"
#include "protocol/session/ExchangeDesk.h"
#include "protocol/session/Session.h"
#include "services/FakeFaultBacklog.h"
#include <psa/crypto.h>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::hostdevice;
using namespace ubisum::session;

namespace {

constexpr uint32_t    kReplyTimeoutS = 30;
constexpr uint32_t    kSeqBlock      = 16;
constexpr uint32_t    kBatchIdBlock  = 16;

// The board's RTC_NOINIT memory, laid out in one mapped file (K-124).
struct RtcMemory {
    OutboxRecordData   outbox;
    SessionCounterData sessionCounter;
    NumberMirrorData   numbers;
};

// The PC's steady clock: keeps running through a process restart, as the
// board's monotonic clock through a reset.
class SteadyClock : public IClock {
public:
    uint64_t nowMonotonicUs() const override
    {
        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
                                         std::chrono::steady_clock::now().time_since_epoch())
                                         .count());
    }
};

class StderrLog : public ILog {
public:
    void write(LogLevel level, const char* tag, const char* fmt, va_list args) override
    {
        static const char* const kLevels[] = {"E", "W", "I", "D"};
        std::fprintf(stderr, "%s %s: ", kLevels[static_cast<int>(level)], tag);
        std::vfprintf(stderr, fmt, args);
        std::fputc('\n', stderr);
    }
};

class NoTimers : public IServiceTimers {
public:
    void arm(ServiceTimer, uint64_t delayUs) override { armedUs = delayUs; }
    void cancel(ServiceTimer) override {}
    bool consume(ServiceTimer) override { return false; }
    uint64_t armedUs = 0;
};

struct Options {
    std::string server = "localhost:8443";
    std::string root;
    std::string keys = UBISUM_TEST_KEYS_DIR;
    std::string data = "hostdevice-data";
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

void queue(F1Outbox& outbox, MessageType type)
{
    OutboxItem item;
    item.type = type;
    item.seq  = outbox.takeSeq();
    outbox.enqueue(item);
}

int run(const Options& o)
{
    if (psa_crypto_init() != PSA_SUCCESS)
        throw std::runtime_error("PSA does not start");
    std::filesystem::create_directories(o.data);
    const size_t   colon = o.server.rfind(':');
    const std::string host = o.server.substr(0, colon);
    const auto        port = static_cast<uint16_t>(std::stoi(o.server.substr(colon + 1)));

    StderrLog   log;
    SteadyClock clock;
    MappedFile  rtcFile(o.data + "/rtc.bin", sizeof(RtcMemory));
    RtcMemory&  rtc = *static_cast<RtcMemory*>(rtcFile.data());

    // NVS and its copy in RTC memory (K-118); a start of the process is a chip reset.
    FileNumberStore     nvsNumbers(o.data + "/nvs-numbers.txt");
    MirroredNumberStore numbers(nvsNumbers, rtc.numbers, log);
    numbers.start();
    BootEpochState   epochState;
    BootEpoch        epoch(numbers, epochState, log);
    epoch.start(ResetReason::Software);
    NumberBlockState seqState;
    NumberBlockState batchIdState;
    NumberBlock      seqs(NumberKind::SeqIssuedUpTo, kSeqBlock, numbers, seqState, log);
    NumberBlock      batchIds(NumberKind::BatchIdIssuedUpTo, kBatchIdBlock, numbers, batchIdState, log);
    seqs.start();
    batchIds.start();

    UtcClockState utcState;   // Unknown at every start: set only from a reply (D6).
    UtcClock      utc(clock, utcState);
    F1Outbox      outbox(rtc.outbox, seqs, epoch, clock, utc, log);
    outbox.start();
    SessionCounters counters(rtc.sessionCounter, log);
    counters.start();

    const envelope::Kid deviceKid = kidFromFile(o.keys + "/test-device.kid");
    HostKey             deviceKey = HostKey::devicePrivate(o.keys + "/test-device.private.pem");
    PsaSigner           signer(deviceKey.id());
    HostCloudKeyStore   cloudKeys(kidFromFile(o.keys + "/test-cloud.kid"), HostKey::cloudPublic(o.keys + "/test-cloud.public.der"));

    // The loop's side, still the host tests' fakes in step (a).
    fakes::ActivityRig       rig;
    ActivityDeps             deps{rig.reg, rig.gate, rig.wake, clock};
    fakes::HostLock          lock;
    fakes::FakeFaultBacklog  faults;
    fakes::FakeWakeSignal    loopWake;
    fakes::FakeWakeSignal    bell;
    fakes::FakeCommandIntake intake;
    reply::ReplyFaultState   replyFaultState;
    reply::ReplyFaultCounter replyFaults(replyFaultState);
    const batch::DeviceIdentity image{"UB-BIKE-1", "host", "0.1.0+host", std::nullopt};

    BatchDeskDeps        batchDeps{outbox, faults, batchIds, epoch, clock, utc, replyFaults, signer, loopWake, log};
    BatchDesk            batches(batchDeps, deviceKid, image);
    reply::ReplyReader   reader(cloudKeys);
    reply::ReplyApplier  applier(utc, outbox, faults, replyFaults, log);
    reply::ReplyDelivery replies(reader, applier, loopWake);
    ExchangeDesk         desk(batches, replies);
    TlsTransport         transport(host, port, readBytes(o.root), kReplyTimeoutS);
    NoTimers             timers;
    Session session(deps, lock, SessionDeps{batches, replies, transport, counters, timers, outbox, bell, clock, log});
    batches.bindSessionBell(bell);
    replies.bindSessionBell(bell);
    outbox.bindSessionBell(bell);
    bell.onWait = [&] { desk.step(0, intake); };   // The loop's pass, while the session waits.
    session.start({});

    queue(outbox, MessageType::Hello);
    queue(outbox, MessageType::Heartbeat);
    outbox.requestSession();
    session.serve();

    std::printf("boot_epoch %u; outbox %s; failed exchanges in a row %u; time %s\n",
                static_cast<unsigned>(epoch.value().value_or(0)), outbox.isEmpty() ? "empty" : "NOT empty",
                static_cast<unsigned>(counters.failedOnNetworkInARow()), utc.now() ? "from the server" : "unknown");
    if (!transport.lastError().empty())
        std::printf("transport: %s\n", transport.lastError().c_str());
    return outbox.isEmpty() ? 0 : 1;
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
