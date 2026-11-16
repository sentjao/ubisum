// EventLoop mechanics with scripted planners (event loop spec 7, 15; decisions
// F4, F10, G7, G13, I1, I5, J2, J11, J16).
#include "core/loop/EventLoop.h"
#include "core/loop/EventPorts.h"
#include "core/loop/FaultDetail.h"
#include "core/loop/SourcePorts.h"
#include "LoopFakes.h"
#include <gtest/gtest.h>

using namespace ubisum;

namespace {
SleepPlan forcedPlan(ForcedCause c) { return SleepPlan::forced(c, 100); }
SleepPlan regularPlan() { return SleepPlan::regular(5'000'000, false, 0); }

struct Fix {
    Log log;
    FakeWakeSignal  wake{&log};
    FakePorts       ports{&log};
    FakeTimerLayout timers{&log};
    FakeMachine     machine{&log};
    FakeFaultSink   faults;
    HostLock        regLock;
    ActivityRegistry reg{faults, faults, regLock};
    FakeSleepPlanner forced, regular;
    FakeLoopClock       clock;
    FakeWatchdog    wd{&log};
    FakeBreadcrumb  crumb{&log};
    FakeRadioPower  radio{&log};
    ForcedSleepData fsd;
    ForcedSleepState forcedState{fsd};
    EventLoop loop{EventLoopDeps{wake, ports, timers, machine, reg, forced, regular, clock,
                                 wd, crumb, faults, radio, forcedState}};
};
}  // namespace

TEST(EventLoop, ForcedPlanBeatsNonEmptyPorts) {
    Fix f;
    f.forced.result = forcedPlan(ForcedCause::IdleLimit);
    f.machine.st = State::Guard;
    f.ports.preload(Event::createMotionStarted());

    SleepPlan plan = f.loop.runUntilSleep();

    EXPECT_EQ(plan.reason(), SleepReason::Forced);
    EXPECT_TRUE(f.machine.handled.empty());       // the event was not delivered
    EXPECT_EQ(f.machine.persistCount, 1);
    EXPECT_EQ(f.radio.forceOffCount, 1);
    EXPECT_TRUE(f.fsd.mark);
    EXPECT_EQ(f.fsd.backoffStep, 1);
    ASSERT_EQ(f.faults.count(FaultKind::AwakeLimit), 1);   // recorded in prepareSleep
    // The detail is the cause and the position (I8).
    EXPECT_EQ(f.faults.records[0].detail,
              awakeLimitDetail(ForcedCause::IdleLimit, State::Guard, Movement::Stopped, PowerMode::Normal));
}

TEST(EventLoop, DeliversEventsThenRegularSleep) {
    Fix f;
    f.regular.result = regularPlan();
    f.ports.preload(Event::createMotionStarted());
    f.ports.preload(Event::createMotionStopped());

    SleepPlan plan = f.loop.runUntilSleep();

    EXPECT_EQ(plan.reason(), SleepReason::Regular);
    ASSERT_EQ(f.machine.handled.size(), 2u);
    EXPECT_EQ(f.machine.handled[0], EventType::MotionStarted);
    EXPECT_EQ(f.machine.handled[1], EventType::MotionStopped);
    EXPECT_EQ(f.ports.deliveredEvents.size(), 2u);
    EXPECT_EQ(f.timers.calls, 3);         // the timer layout line runs every pass (J2)
    EXPECT_EQ(f.radio.forceOffCount, 0);
    EXPECT_EQ(f.machine.persistCount, 1);

    // Watchdog: one subscription for the whole run of events, one feed each.
    EXPECT_EQ(f.wd.subscribeCount, 1);
    EXPECT_EQ(f.wd.feedCount, 2);
    EXPECT_FALSE(f.wd.subscribed);                // unsubscribed on return

    // Per pass: layout -> take -> begin -> handle -> end -> delivered -> feed.
    const Log expect = {
        "layout", "take", "begin", "handle", "end", "delivered", "feed",
        "layout", "take", "begin", "handle", "end", "delivered", "feed",
        "layout", "persist",
    };
    EXPECT_EQ(f.log, expect);
}

// The wait gets an absolute moment: the earliest of the two planners' (I5).
TEST(EventLoop, WaitsUntilTheEarliestMoment) {
    Fix f;
    f.forced.timeout = 1000;
    f.regular.script = {std::nullopt};   // first pass: no plan -> wait
    f.regular.result = regularPlan();    // second pass: sleep
    f.regular.timeout = 500;

    SleepPlan plan = f.loop.runUntilSleep();

    EXPECT_EQ(plan.reason(), SleepReason::Regular);
    ASSERT_EQ(f.wake.waits.size(), 1u);
    EXPECT_EQ(*f.wake.waits[0], 500u);
    EXPECT_EQ(f.wd.unsubscribeCount, 2);  // before the wait, and on return
}

TEST(EventLoop, NoMomentMeansWaitWithoutDeadline) {
    Fix f;
    f.regular.script = {std::nullopt};
    f.regular.result = regularPlan();
    f.loop.runUntilSleep();
    ASSERT_EQ(f.wake.waits.size(), 1u);
    EXPECT_FALSE(f.wake.waits[0].has_value());
}

// The next timer to lay out ends the wait too: the earliest of the three
// moments, whichever gives it.
TEST(EventLoop, WaitsUntilTheNextTimerToLayOut)
{
    for (const uint64_t timer : {300u, 700u, 2000u})
    {
        SCOPED_TRACE(timer);
        Fix f;
        f.forced.timeout = 1000;
        f.regular.timeout = 500;
        f.timers.layoutDeadline = timer;
        f.regular.script = {std::nullopt};
        f.regular.result = regularPlan();
        f.loop.runUntilSleep();
        ASSERT_EQ(f.wake.waits.size(), 1u);
        EXPECT_EQ(*f.wake.waits[0], std::min<uint64_t>(timer, 500u));
    }
}

// No planner moment at all (a position without guards, sleep not allowed): the
// timer alone bounds the wait, so the loop cannot sleep through it.
TEST(EventLoop, TimerAloneBoundsTheWait)
{
    Fix f;
    f.timers.layoutDeadline = 42;
    f.regular.script = {std::nullopt};
    f.regular.result = regularPlan();
    f.loop.runUntilSleep();
    ASSERT_EQ(f.wake.waits.size(), 1u);
    ASSERT_TRUE(f.wake.waits[0].has_value());
    EXPECT_EQ(*f.wake.waits[0], 42u);
}

// OperationStuck already has OperationTimeout from checkGuards (J11).
TEST(EventLoop, OperationStuckDoesNotRecordAwakeLimit) {
    Fix f;
    f.forced.result = forcedPlan(ForcedCause::OperationStuck);
    SleepPlan plan = f.loop.runUntilSleep();
    EXPECT_EQ(plan.reason(), SleepReason::Forced);
    EXPECT_EQ(f.radio.forceOffCount, 1);
    EXPECT_TRUE(f.fsd.mark);
    EXPECT_EQ(f.faults.count(FaultKind::AwakeLimit), 0);
}

// The first entry marks the loop started: a start() after it is refused (J16).
TEST(EventLoop, MarksTheLoopStarted) {
    Fix f;
    f.regular.result = regularPlan();
    f.loop.runUntilSleep();
    ActivityRig rig;   // a separate gate/clock; the registry under test is f.reg
    ActivityDeps deps{f.reg, rig.gate, rig.wake, rig.clock};
    HostLock lateLock;
    TestSource late{deps, lateLock};
    late.start();
    EXPECT_EQ(f.faults.countContract(ContractViolationKind::RegistrationAfterLoopStart), 1);
}

// The breadcrumb names the event and the position at entry (G7).
TEST(EventLoop, BreadcrumbCarriesEventAndPosition) {
    Fix f;
    f.regular.result = regularPlan();
    f.machine.st = State::Incident;
    f.machine.mv = Movement::Moving;
    f.ports.preload(Event::createTamperA());
    f.loop.runUntilSleep();
    EXPECT_EQ(f.crumb.lastEventType, static_cast<uint16_t>(EventType::TamperA));
    EXPECT_EQ(f.crumb.lastState, static_cast<uint8_t>(State::Incident));
    EXPECT_EQ(f.crumb.lastMovement, static_cast<uint8_t>(Movement::Moving));
}

// The command receipt through the loop, with the real command port: still
// "not handled" while the machine handles the command, "handled" right after.
TEST(EventLoop, CommandReceiptComesAfterHandle)
{
    struct Put {
        const char* name;
        void (*call)(ICommandEvents&);
    };
    const Put commands[] = {
        {"cmdStolen", [](ICommandEvents& c) { c.cmdStolen(7); }},
        {"cmdCloseIncident", [](ICommandEvents& c) { c.cmdCloseIncident(7, 3); }},
        {"cmdSetConfig", [](ICommandEvents& c) { c.cmdSetConfig(7); }},
        {"cmdOta", [](ICommandEvents& c) { c.cmdOta(7); }},
        {"cmdCloseStolen", [](ICommandEvents& c) { c.cmdCloseStolen(7, 3); }},
        {"cmdRefused",
         [](ICommandEvents& c) { c.cmdRefused(7, {NackReason::UnknownCommand, InvalidReason::Undecodable, 0}); }},
    };
    for (const Put& put : commands)
    {
        SCOPED_TRACE(put.name);
        Log              log;
        FakeWakeSignal   wake{&log};
        FakePortLock     lock;
        FakeFaultSink    faults;
        CommandPort      port{lock, wake, faults};
        PortSet          ports;
        FakeTimerLayout  timers{&log};
        FakeMachine      machine{&log};
        HostLock         regLock;
        ActivityRegistry reg{faults, faults, regLock};
        FakeSleepPlanner forced;
        FakeSleepPlanner regular;
        FakeLoopClock    clock;
        FakeWatchdog     wd{&log};
        FakeBreadcrumb   crumb{&log};
        FakeRadioPower   radio{&log};
        ForcedSleepData  fsd;
        ForcedSleepState forcedState{fsd};
        EventLoop loop{EventLoopDeps{wake, ports, timers, machine, reg, forced, regular, clock, wd, crumb, faults,
                                     radio, forcedState}};
        ports.add(port);
        regular.result = regularPlan();

        int handledInside = 0;
        machine.onHandle = [&](const Event& e) {
            EXPECT_TRUE(e.isCommand());
            EXPECT_FALSE(port.lastCommandHandled()) << "the receipt came before handle() ended";
            ++handledInside;
        };
        put.call(port);
        loop.runUntilSleep();

        EXPECT_EQ(handledInside, 1);
        EXPECT_TRUE(port.lastCommandHandled()) << "no receipt after handle()";
        EXPECT_TRUE(faults.records.empty());
    }
}
