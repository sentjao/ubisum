// The device on the PC (K-119): the F1 numbers, outbox, batch and reply desks
// and the session - the firmware's own code - talking to a server over plain
// HTTP. Signed with the TEST device key, trusting the TEST cloud key. Not run
// by ctest: it needs a server.
//
//   contracts/device> tools\.venv\Scripts\python tools\test_server.py
//   firmware/host>    build-msvc\Debug\ubisum_pc_device.exe
//
// The server's address: UBISUM_SERVER=host:port, 127.0.0.1:8080 by default.
#include "HttpTransport.h"
#include "SampleFiles.h"
#include "TestKeys.h"
#include "commands/FakeCommandIntake.h"
#include "core/UtcClock.h"
#include "core/numbers/BootEpoch.h"
#include "core/numbers/BootEpochState.h"
#include "core/numbers/INumberStore.h"
#include "core/numbers/NumberBlock.h"
#include "core/numbers/NumberBlockState.h"
#include "core/outbox/F1Outbox.h"
#include "core/outbox/OutboxRecordData.h"
#include "core/session/SessionCounters.h"
#include "loop/ActivityRig.h"
#include "loop/FakeWakeSignal.h"
#include "loop/HostLock.h"
#include "protocol/reply/ReplyApplier.h"
#include "protocol/reply/ReplyDelivery.h"
#include "protocol/reply/ReplyReader.h"
#include "protocol/session/ExchangeDesk.h"
#include "protocol/session/Session.h"
#include "services/FakeFaultBacklog.h"
#include "services/FakeLog.h"
#include <psa/crypto.h>
#include <gtest/gtest.h>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::session;
using namespace ubisum::tests;

namespace {

constexpr uint32_t kReplyTimeoutS = 30;

class MemoryNumberStore : public INumberStore {
public:
    LoadOutcome load(NumberKind kind, uint32_t& value) override
    {
        const auto it = values.find(kind);
        if (it == values.end())
            return LoadOutcome::Absent;
        value = it->second;
        return LoadOutcome::Found;
    }
    bool save(NumberKind kind, uint32_t value) override
    {
        values[kind] = value;
        return true;
    }
    std::map<NumberKind, uint32_t> values;
};

class RecordingTimers : public IServiceTimers {
public:
    void arm(ServiceTimer, uint64_t delayUs) override { armed.push_back(delayUs); }
    void cancel(ServiceTimer) override {}
    bool consume(ServiceTimer) override { return false; }
    std::vector<uint64_t> armed;
};

// UBISUM_SERVER=host:port, or the test server's default.
std::pair<std::string, uint16_t> serverAddress()
{
    const char* text = std::getenv("UBISUM_SERVER");
    const std::string address = text ? text : "127.0.0.1:8080";
    const size_t colon = address.rfind(':');
    return {address.substr(0, colon), static_cast<uint16_t>(std::stoi(address.substr(colon + 1)))};
}

OutboxItem item(MessageType type)
{
    OutboxItem i;
    i.type = type;
    return i;
}

class PcDevice : public ::testing::Test {
protected:
    PcDevice()
    {
        std::memset(&record_, 0, sizeof record_);
        std::memset(&counterRecord_, 0, sizeof counterRecord_);
        epoch_.start(ResetReason::PowerOn);
        seqs_.start();
        batchIds_.start();
        outbox_.start();
        counters_.start();
        EXPECT_EQ(keys_.add(cloudKid_, publicPointFromDer("keys/test-cloud.public.der")), PSA_SUCCESS);
        batches_.bindSessionBell(bell_);
        replies_.bindSessionBell(bell_);
        outbox_.bindSessionBell(bell_);
        bell_.onWait = [this] { desk_.step(0, intake_); };   // The loop's pass, while the session waits.
        session_.start({});
    }

    void queue(MessageType type)
    {
        OutboxItem i = item(type);
        i.seq = outbox_.takeSeq();
        outbox_.enqueue(i);
    }

    // One session, as the machine orders it; true when the outbox emptied.
    bool session()
    {
        outbox_.requestSession();
        session_.serve();
        if (!transport_.lastError().empty())
        {
            std::printf("transport: %s\n", transport_.lastError().c_str());
        }
        return outbox_.isEmpty();
    }

    PsaCrypto                psa_;
    fakes::ActivityRig       rig_;
    fakes::HostLock          lock_;
    MemoryNumberStore        store_;
    NumberBlockState         seqState_;
    NumberBlockState         batchIdState_;
    BootEpochState           epochState_;
    UtcClockState            utcState_;
    fakes::FakeLog           log_;
    UtcClock                 utc_{rig_.clock, utcState_};
    BootEpoch                epoch_{store_, epochState_, log_};
    NumberBlock              seqs_{NumberKind::SeqIssuedUpTo, 16, store_, seqState_, log_};
    NumberBlock              batchIds_{NumberKind::BatchIdIssuedUpTo, 16, store_, batchIdState_, log_};
    OutboxRecordData         record_;
    F1Outbox                 outbox_{record_, seqs_, epoch_, rig_.clock, utc_, log_};
    SessionCounterData       counterRecord_;
    SessionCounters          counters_{counterRecord_, log_};
    fakes::FakeFaultBacklog  faults_;
    reply::ReplyFaultState   replyFaultState_;
    reply::ReplyFaultCounter replyFaults_{replyFaultState_};
    TestSigner               signer_{privateScalarFromPem("keys/test-device.private.pem")};
    const Bytes              cloudKid_       = kidFromText(readSampleText("keys/test-cloud.kid"));
    const Bytes              deviceKidBytes_ = kidFromText(readSampleText("keys/test-device.kid"));
    TestCloudKeyStore        keys_;
    fakes::FakeWakeSignal    loopWake_;
    fakes::FakeWakeSignal    bell_;
    fakes::FakeCommandIntake intake_;
    const batch::DeviceIdentity image_{"UB-BIKE-1", "pc", "0.1.0+pc", std::nullopt};   // Before the desk that keeps it.
    BatchDeskDeps            batchDeps_{outbox_, faults_, batchIds_, epoch_, rig_.clock, utc_, replyFaults_, signer_, loopWake_, log_};
    BatchDesk                batches_{batchDeps_, [this] {
                                 envelope::Kid kid{};
                                 std::copy(deviceKidBytes_.begin(), deviceKidBytes_.end(), kid.begin());
                                 return kid;
                             }(), image_};
    reply::ReplyReader       reader_{keys_};
    reply::ReplyApplier      applier_{utc_, outbox_, faults_, replyFaults_, log_};
    reply::ReplyDelivery     replies_{reader_, applier_, loopWake_};
    ExchangeDesk             desk_{batches_, replies_};
    pcdevice::HttpTransport  transport_{serverAddress().first, serverAddress().second, kReplyTimeoutS};
    RecordingTimers          timers_;
    Session                  session_{rig_.deps, lock_, SessionDeps{batches_, replies_, transport_, counters_, timers_, outbox_, bell_, rig_.clock, log_}};
};

} // namespace

// A first start: HELLO and a HEARTBEAT, acknowledged; the clock from the server.
TEST_F(PcDevice, TheFirstSession)
{
    queue(MessageType::Hello);
    queue(MessageType::Heartbeat);
    ASSERT_TRUE(session()) << "the outbox did not empty";
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 0u);
    EXPECT_TRUE(timers_.armed.empty()) << "a retry was armed";
    EXPECT_TRUE(utc_.now()) << "no time from the server";
}

// Session after session: each batch numbered anew, each acknowledged.
TEST_F(PcDevice, SessionAfterSession)
{
    for (int i = 0; i < 3; ++i)
    {
        queue(MessageType::Heartbeat);
        ASSERT_TRUE(session()) << "session " << i + 1;
    }
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 0u);
}

// With no server: the exchange fails, the item stays, the ladder's first step.
TEST_F(PcDevice, NoServer)
{
    if (!std::getenv("UBISUM_NO_SERVER"))
        GTEST_SKIP() << "set UBISUM_NO_SERVER=1 with the server stopped";
    queue(MessageType::Heartbeat);
    EXPECT_FALSE(session());
    EXPECT_EQ(counters_.failedOnNetworkInARow(), 1u);
    EXPECT_EQ(timers_.armed.size(), 1u);
}
