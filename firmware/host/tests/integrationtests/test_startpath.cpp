// The path of a start, as CoreAssembly::start() chooses it from the start's
// facts and the stored snapshot: the recovery path after a chip reset or when
// the snapshot holds no usable position; otherwise the deep-sleep wake goes
// on where it slept. And what the start records about a lost snapshot, tells
// the services and writes into the log.
#include "assembly/Assembly.h"
#include "assembly/PowerCut.h"
#include "assembly/RigTime.h"
#include "assembly/World.h"
#include "core/MachineSnapshot.h"
#include "core/StoreErrorCodes.h"
#include "core/loop/FaultKind.h"
#include "core/loop/OperationKind.h"
#include "core/loop/StartFacts.h"
#include <gtest/gtest.h>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

constexpr uint32_t kTimerWake = static_cast<uint32_t>(WakeReason::Timer);

std::unique_ptr<Assembly> boot(World& w, StartInfo info)
{
    return std::make_unique<Assembly>(w, info, Assembly::Options{});
}

// A bound device in Guard, asleep: the snapshot holds Guard, the timer table
// the heartbeat.
void boundAndAsleepInGuard(World& w)
{
    auto a = boot(w, Assembly::fresh());
    a->toGuard();
    w.bound = true;
    const std::optional<SleepPlan> p = a->settle();
    ASSERT_TRUE(p.has_value());
    ASSERT_TRUE(a->last.closeAndCheck(*p));
}

uint64_t heartbeatDeadline(const World& w)
{
    return w.rtc.entries[entryId(TimerType::Heartbeat)].deadlineUs;
}

bool logHas(const Assembly& a, const std::string& text)
{
    for (const std::string& line : a.log.lines)
    {
        if (line.find(text) != std::string::npos)
            return true;
    }
    return false;
}

}  // namespace

// --- The path by the facts and the snapshot ---------------------------------

// A wake with a usable position goes on where it slept: the timer table is
// kept, the binding is not told again, the machine wakes in Guard.
TEST(StartPath, WakeWithAPositionGoesOn)
{
    World w;
    boundAndAsleepInGuard(w);
    ASSERT_FALSE(HasFatalFailure());
    const uint64_t heartbeat = heartbeatDeadline(w);

    auto b = boot(w, Assembly::deepSleepWake());
    ASSERT_TRUE(b->binding.started.has_value());
    EXPECT_FALSE(b->binding.started->recover);
    EXPECT_EQ(b->binding.toldAgain, 0);
    EXPECT_TRUE(b->ts.isArmed(TimerType::Heartbeat));
    EXPECT_EQ(heartbeatDeadline(w), heartbeat);
    b->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(b->faults.count(FaultKind::SnapshotLost), 0);
}

// A reset with a usable position is the recovery path: the binding is told
// again, and in Guard the machine ignores it.
TEST(StartPath, ResetWithAPositionIsTheRecoveryPath)
{
    World w;
    boundAndAsleepInGuard(w);
    ASSERT_FALSE(HasFatalFailure());
    w.loseRtc();

    auto b = boot(w, Assembly::resetInfo(ResetReason::Brownout));
    ASSERT_TRUE(b->binding.started.has_value());
    EXPECT_TRUE(b->binding.started->recover);
    EXPECT_EQ(b->binding.toldAgain, 1);
    b->settle();
    b->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(b->faults.count(FaultKind::SnapshotLost), 0);
}

// A wake whose snapshot holds no position is the recovery path too: the
// timer table is cleared, the bound device is told its binding again and
// leaves Setup for Guard. No lost snapshot: the record was read.
TEST(StartPath, WakeWithoutAPositionIsTheRecoveryPath)
{
    World w;
    boundAndAsleepInGuard(w);
    ASSERT_FALSE(HasFatalFailure());
    ASSERT_TRUE(w.nvs.stored.has_value());
    w.nvs.stored->position.reset();
    const uint32_t ignored = w.diagnostics[Counter::IgnoredEvents];

    auto b = boot(w, Assembly::deepSleepWake());
    ASSERT_TRUE(b->binding.started.has_value());
    EXPECT_TRUE(b->binding.started->recover);
    EXPECT_EQ(b->binding.toldAgain, 1);
    EXPECT_EQ(b->faults.count(FaultKind::SnapshotLost), 0);
    b->settle();
    b->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(b->count(Counter::IgnoredEvents), ignored) << "the binding came in Setup, not as a repeat";
}

// --- A lost snapshot ---------------------------------------------------------

// No snapshot on a bound device, after a wake: the snapshot is lost. One
// urgent SnapshotLost with "no record", the recovery path, the binding told
// again: Setup, then Guard.
TEST(StartPath, NoSnapshotOnABoundDeviceIsOneLostSnapshot)
{
    World w;
    boundAndAsleepInGuard(w);
    ASSERT_FALSE(HasFatalFailure());
    w.nvs.stored.reset();

    auto b = boot(w, Assembly::deepSleepWake());
    EXPECT_EQ(b->faults.count(FaultKind::SnapshotLost), 1);
    EXPECT_EQ(b->faults.lastDetail(FaultKind::SnapshotLost), kStoreRecordNotFound);
    ASSERT_TRUE(b->binding.started.has_value());
    EXPECT_TRUE(b->binding.started->recover);
    EXPECT_FALSE(b->ts.isArmed(TimerType::Heartbeat)) << "the timer table was cleared";
    b->settle();
    b->expectPosition(State::Guard, Movement::Stopped);
}

// The same after a reset: one row.
TEST(StartPath, NoSnapshotOnABoundDeviceAfterAResetIsOneLostSnapshot)
{
    World w;
    boundAndAsleepInGuard(w);
    ASSERT_FALSE(HasFatalFailure());
    w.nvs.stored.reset();
    w.loseRtc();

    auto b = boot(w, Assembly::resetInfo(ResetReason::Panic));
    EXPECT_EQ(b->faults.count(FaultKind::SnapshotLost), 1);
    EXPECT_EQ(b->faults.lastDetail(FaultKind::SnapshotLost), kStoreRecordNotFound);
}

// No snapshot and no binding: a new device. Nothing is lost, nothing is
// recorded; the device waits in Setup.
TEST(StartPath, NoSnapshotWithoutABindingIsANewDevice)
{
    World w;
    auto a = boot(w, Assembly::fresh());
    EXPECT_EQ(a->faults.count(FaultKind::SnapshotLost), 0);
    ASSERT_TRUE(a->binding.started.has_value());
    EXPECT_TRUE(a->binding.started->recover);
    EXPECT_EQ(a->binding.toldAgain, 0);
    a->settle();
    a->expectPosition(State::Setup, Movement::Stopped);
}

// A wake without a snapshot on a device not yet bound: the recovery path,
// no row.
TEST(StartPath, WakeWithoutASnapshotOrABindingRecordsNothing)
{
    World w;
    {
        auto a = boot(w, Assembly::fresh());
        a->settle();
    }
    w.nvs.stored.reset();

    auto b = boot(w, Assembly::deepSleepWake());
    EXPECT_EQ(b->faults.count(FaultKind::SnapshotLost), 0);
    ASSERT_TRUE(b->binding.started.has_value());
    EXPECT_TRUE(b->binding.started->recover);
}

// A snapshot that cannot be read: the store records the loss with its own
// code, and the start adds no second row. The recovery path; the binding
// told again.
TEST(StartPath, UnreadableSnapshotIsRecordedOnceByTheStore)
{
    World w;
    boundAndAsleepInGuard(w);
    ASSERT_FALSE(HasFatalFailure());
    w.nvs.loadError = 0x1107;   // ESP_ERR_NVS_INVALID_HANDLE: a read error, not "no record"

    auto b = boot(w, Assembly::deepSleepWake());
    EXPECT_EQ(b->faults.count(FaultKind::SnapshotLost), 1);
    EXPECT_EQ(b->faults.lastDetail(FaultKind::SnapshotLost), 0x1107);
    ASSERT_TRUE(b->binding.started.has_value());
    EXPECT_TRUE(b->binding.started->recover);
    EXPECT_EQ(b->binding.toldAgain, 1);
    b->settle();
    b->expectPosition(State::Guard, Movement::Stopped);
}

// The lost snapshot's row goes with the HELLO of the recovery path: the flag
// of the fault port is taken off after it was recorded, the binding told
// again brings the binding HELLO, and no fault report of its own is sent.
TEST(StartPath, TheLostSnapshotGoesWithTheHello)
{
    World w;
    boundAndAsleepInGuard(w);
    ASSERT_FALSE(HasFatalFailure());
    w.nvs.stored.reset();
    const int hellos = w.outbox.countOf(MessageType::Hello);
    const int reports = w.outbox.countOf(MessageType::FaultReport);

    auto b = boot(w, Assembly::deepSleepWake());
    EXPECT_FALSE(b->faultPort.nonEmpty());
    b->settle();
    EXPECT_EQ(w.outbox.countOf(MessageType::Hello), hellos + 1);
    const OutboxItem* hello = w.outbox.last(MessageType::Hello);
    ASSERT_NE(hello, nullptr);
    EXPECT_EQ(hello->helloReason, HelloReason::Binding);
    EXPECT_EQ(w.outbox.countOf(MessageType::FaultReport), reports);
    EXPECT_TRUE(b->recorder.hasOutstandingRows()) << "the row waits for the HELLO's sending";
}

// --- What the services are told -----------------------------------------------

// Every service is told the same: the path and the wake mask.
TEST(StartPath, EveryServiceIsToldThePathAndTheWake)
{
    World w;
    boundAndAsleepInGuard(w);
    ASSERT_FALSE(HasFatalFailure());

    auto b = boot(w, Assembly::deepSleepWake());
    for (const std::optional<ServiceStart>* told : {&b->battery.started, &b->auth.started, &b->binding.started})
    {
        ASSERT_TRUE(told->has_value());
        EXPECT_FALSE((*told)->recover);
        EXPECT_EQ((*told)->wake, kTimerWake);
    }
}

// After a reset no wake is told.
TEST(StartPath, AResetTellsNoWake)
{
    World w;
    auto a = boot(w, Assembly::resetInfo(ResetReason::PowerOn));
    for (const std::optional<ServiceStart>* told : {&a->battery.started, &a->auth.started, &a->binding.started})
    {
        ASSERT_TRUE(told->has_value());
        EXPECT_TRUE((*told)->recover);
        EXPECT_EQ((*told)->wake, 0u);
    }
}

// --- An urgent fault lost in sleep -------------------------------------------

namespace {

// Guard plans the sleep and the gate closes; then a service records an
// urgent fault. The flag of the fault port dies with the sleep, the row stays.
void urgentFaultRecordedBeforeTheSleep(World& w)
{
    auto a = boot(w, Assembly::fresh());
    a->toGuard();
    w.bound = true;
    const std::optional<SleepPlan> p = a->settle();
    ASSERT_TRUE(p.has_value());
    ASSERT_TRUE(a->last.closeAndCheck(*p));
    a->recordFault(FaultKind::ServiceDegraded, static_cast<uint16_t>(OperationKind::PmuRead));
}

}  // namespace

// The wake path tells the urgent fault again.
TEST(StartPath, TheWakePathAnnouncesAnUrgentFaultLostInSleep)
{
    World w;
    urgentFaultRecordedBeforeTheSleep(w);
    ASSERT_FALSE(HasFatalFailure());

    auto b = boot(w, Assembly::deepSleepWake());
    EXPECT_TRUE(b->faultPort.nonEmpty());
}

// A wake on the recovery path does not: its rows go with the HELLO.
TEST(StartPath, TheRecoveryPathOfAWakeDoesNotAnnounce)
{
    World w;
    urgentFaultRecordedBeforeTheSleep(w);
    ASSERT_FALSE(HasFatalFailure());
    ASSERT_TRUE(w.nvs.stored.has_value());
    w.nvs.stored->position.reset();

    auto b = boot(w, Assembly::deepSleepWake());
    EXPECT_FALSE(b->faultPort.nonEmpty());
    EXPECT_TRUE(b->recorder.hasOutstandingRows());
}

// --- The breadcrumb in the log -------------------------------------------------

// A hang while the loop handled a movement in Guard: after the watchdog reset
// the start logs where the loop was.
TEST(StartPath, ABreadcrumbFoundAfterAHangIsLogged)
{
    World w;
    {
        auto a = boot(w, Assembly::fresh());
        a->toGuard();
        a->crumb.onBegin = [](EventType t, State s, Movement, PowerMode) {
            if (t == EventType::MotionStarted && s == State::Guard)
            {
                throw PowerCut{};
            }
        };
        a->post(Event::createMotionStarted());
        a->settle();
        ASSERT_TRUE(a->powerCut);
    }
    w.loseRtc();

    auto b = boot(w, Assembly::resetInfo(ResetReason::Watchdog));
    EXPECT_TRUE(logHas(*b, "hang at: event MotionStarted, state Guard, movement Stopped, power Normal"));
}

// No hang, no line.
TEST(StartPath, NoBreadcrumbNoLine)
{
    World w;
    auto a = boot(w, Assembly::resetInfo(ResetReason::PowerOn));
    EXPECT_FALSE(logHas(*a, "hang at"));
}
