// EventLoop mechanics with scripted planners (event loop spec 7, 15; decisions
// F4, F10, G7, G13, I1, I5, J2, J11, J16).
#include "commands/FakeCommandIntake.h"
#include "commands/FakeCommandSeqView.h"
#include "commands/FakeConfigIntake.h"
#include "commands/FakeOtaIntake.h"
#include "commands/FakePowerModeView.h"
#include "commands/ReplyCommand.h"
#include "commands/ScriptedReplyDelivery.h"
#include "commands/TestCommandData.h"
#include "core/commands/CommandProcessor.h"
#include "core/loop/EventLoop.h"
#include "core/loop/EventPorts.h"
#include "core/loop/FaultDetail.h"
#include "loop/ActivityRig.h"
#include "loop/FakeBreadcrumb.h"
#include "loop/FakeFaultSink.h"
#include "loop/FakeLoopClock.h"
#include "loop/FakeMachine.h"
#include "loop/FakePorts.h"
#include "loop/FakeRadioPower.h"
#include "loop/FakeSleepPlanner.h"
#include "loop/FakeTimerLayout.h"
#include "loop/FakeWakeSignal.h"
#include "loop/FakeWatchdog.h"
#include "loop/HostLock.h"
#include "loop/Log.h"
#include "loop/TestSource.h"
#include "services/FakeDiagnostics.h"
#include <gtest/gtest.h>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {
SleepPlan forcedPlan(ForcedCause c) { return SleepPlan::forced(c, 100); }
SleepPlan regularPlan() { return SleepPlan::regular(5'000'000, false, 0); }

struct Fix {
    Log log;
    FakeWakeSignal  wake{&log};
    FakePorts       ports{&log};
    FakeTimerLayout timers{&log};
    ScriptedReplyDelivery delivery{&log};
    FakeCommandIntake     commands;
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
    EventLoop loop{EventLoopDeps{wake, ports, timers, delivery, commands, machine, reg, forced, regular, clock,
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

    // Per pass: layout -> step -> take -> begin -> handle -> end -> delivered -> feed.
    const Log expect = {
        "layout", "step", "take", "begin", "handle", "end", "delivered", "feed",
        "layout", "step", "take", "begin", "handle", "end", "delivered", "feed",
        "layout", "step", "persist",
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
    late.start({});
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

// The reply's line runs after the timer lay-out and before the forced plan:
// an acknowledgement is applied even before an emergency sleep.
TEST(EventLoop, ReplyStepComesAfterLayoutAndBeforeTheForcedPlan)
{
    Fix f;
    f.forced.result = forcedPlan(ForcedCause::IdleLimit);
    f.forced.log = &f.log;
    f.forced.name = "forced";
    f.loop.runUntilSleep();
    ASSERT_GE(f.log.size(), 4u);
    EXPECT_EQ(f.log[0], "layout");
    EXPECT_EQ(f.log[1], "step");
    EXPECT_EQ(f.log[2], "forced.plan") << "the forced plan was asked before the reply";
    EXPECT_EQ(f.log[3], "persist");
    EXPECT_EQ(f.delivery.steps, 1);
    EXPECT_EQ(f.forced.planCount, 1);
}

namespace {

// The loop with the real command processor as its only port. The machine moves
// L for every command it handles.
struct CommandFix {
    Log                   log;
    FakeWakeSignal        wake{&log};
    FakeTimerLayout       timers{&log};
    ScriptedReplyDelivery delivery{&log};
    FakeCommandSeqView    commandSeq;
    FakePowerModeView     power;
    FakeConfigIntake      config;
    FakeOtaIntake         ota;
    FakeDiagnostics       diagnostics;
    FakeFaultSink         faults;
    CommandProcessor      processor{CommandProcessorDeps{commandSeq, power, config, ota, diagnostics, faults}};
    PortSet               ports;
    FakeMachine           machine{&log};
    HostLock              regLock;
    ActivityRegistry      reg{faults, faults, regLock};
    FakeSleepPlanner      forced;
    FakeSleepPlanner      regular;
    FakeLoopClock         clock;
    FakeWatchdog          wd{&log};
    FakeBreadcrumb        crumb{&log};
    FakeRadioPower        radio{&log};
    ForcedSleepData       fsd;
    ForcedSleepState      forcedState{fsd};
    EventLoop loop{EventLoopDeps{wake, ports, timers, delivery, processor, machine, reg, forced, regular, clock, wd,
                                 crumb, faults, radio, forcedState}};
    std::vector<int> handledInPass;   // The pass (timer lay-outs so far) of each handled command.

    CommandFix()
    {
        ports.add(processor);
        regular.result = regularPlan();
        machine.onHandle = [this](const Event& e) {
            EXPECT_TRUE(e.isCommand());
            EXPECT_FALSE(processor.isIdle()) << "the reply let go while its command is handled";
            commandSeq.last = e.cmdSeq();
            handledInPass.push_back(timers.calls);
        };
    }
};

}  // namespace

// A reply handed over in the pass's step: its first command goes out in that
// same pass, the next in the next pass, and the reply is let go before sleep.
TEST(EventLoop, CommandsGoOutOnePerPassFromTheStepsPass)
{
    CommandFix f;
    f.delivery.waiting.push_back({ReplyCommand{5, DecodedCommand::stolen()},
                                  ReplyCommand{6, DecodedCommand::closeIncident(3)}});
    const SleepPlan plan = f.loop.runUntilSleep();
    EXPECT_EQ(plan.reason(), SleepReason::Regular);
    ASSERT_EQ(f.machine.handled.size(), 2u);
    EXPECT_EQ(f.machine.handled[0], EventType::CmdStolen);
    EXPECT_EQ(f.machine.handled[1], EventType::CmdCloseIncident);
    EXPECT_EQ(f.handledInPass, (std::vector<int>{1, 2})) << "not one command per pass from the first";
    EXPECT_TRUE(f.processor.isIdle());
    EXPECT_TRUE(f.faults.records.empty());
}

// Every command kind is handed to the machine once; whatever the cell did,
// the processor moves on and lets the reply go.
TEST(EventLoop, EveryCommandKindIsDeliveredWhateverTheCell)
{
    const DecodedCommand kinds[] = {
        DecodedCommand::stolen(),
        DecodedCommand::closeIncident(3),
        DecodedCommand::setConfig(kTestConfigBytes, kTestConfigHash),
        DecodedCommand::ota(300'000'000, kTestImagePath),
        DecodedCommand::closeStolen(3),
        DecodedCommand::refused({NackReason::UnknownCommand, InvalidReason::Undecodable, 0}),
    };
    for (const DecodedCommand& kind : kinds)
    {
        SCOPED_TRACE(static_cast<int>(kind.kind()));
        CommandFix f;
        f.delivery.waiting.push_back({ReplyCommand{7, kind}});
        f.loop.runUntilSleep();
        EXPECT_EQ(f.machine.handled.size(), 1u);
        EXPECT_TRUE(f.processor.isIdle()) << "the reply was not let go";
        EXPECT_TRUE(f.faults.records.empty());
    }
}

// A forced plan while the processor still holds commands: the device sleeps,
// the commands not handed out are lost with RAM, L stays where it was -- the
// cloud sends them again.
TEST(EventLoop, ForcedPlanLosesTheCommandsNotHandedOut)
{
    CommandFix f;
    f.forced.script = {std::nullopt};   // first pass: no forced plan
    f.forced.result = forcedPlan(ForcedCause::IdleLimit);
    f.delivery.waiting.push_back({ReplyCommand{5, DecodedCommand::stolen()},
                                  ReplyCommand{6, DecodedCommand::stolen()}});
    const SleepPlan plan = f.loop.runUntilSleep();
    EXPECT_EQ(plan.reason(), SleepReason::Forced);
    EXPECT_EQ(f.machine.handled.size(), 1u);
    EXPECT_EQ(f.commandSeq.last, 5u);
}

// While the processor holds a reply, the step hands it no other: the next
// reply waits in the receive buffer until the processor is idle.
TEST(EventLoop, NextReplyWaitsForAnIdleProcessor)
{
    CommandFix f;
    // The scripted planner does not look at the ports: it lets two passes go
    // by without a plan, enough for the second reply.
    f.regular.script = {std::nullopt, std::nullopt};
    f.delivery.waiting.push_back({ReplyCommand{5, DecodedCommand::stolen()},
                                  ReplyCommand{6, DecodedCommand::stolen()}});
    f.delivery.waiting.push_back({ReplyCommand{7, DecodedCommand::stolen()}});
    f.loop.runUntilSleep();
    EXPECT_EQ(f.machine.handled.size(), 3u);
    EXPECT_EQ(f.faults.countContract(ContractViolationKind::BeginWhileBusy), 0);
    EXPECT_TRUE(f.processor.isIdle());
}
