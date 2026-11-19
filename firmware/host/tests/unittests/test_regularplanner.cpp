// RegularSleepPlanner: four conditions and the wait moment (event loop spec
// 11.3, 15; decisions F4, G4, G5, H9, I1, I4, I6, J14).
#include "core/loop/LoopConfig.h"
#include "core/loop/OpToken.h"
#include "core/loop/RegularSleepPlanner.h"
#include "loop/ActivityRig.h"
#include "loop/FakeExternalPower.h"
#include "loop/FakeMachine.h"
#include "loop/FakePorts.h"
#include "loop/FakeTimerSchedule.h"
#include "loop/HostLock.h"
#include "loop/TestSource.h"
#include <gtest/gtest.h>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {
struct Fix {
    ActivityRig       rig;
    FakePorts         ports;
    FakeMachine       machine;
    FakeExternalPower   power;
    FakeTimerSchedule timers;
    RegularSleepPlanner planner{ports, rig.reg, machine, power, timers};
};
constexpr uint64_t kBase = 10'000'000;  // 10 s
}  // namespace

TEST(RegularPlanner, PlansWhenDeadlineFarEnough) {
    Fix f;
    f.timers.next = kBase + 2'000'000;   // 2 s away
    auto p = f.planner.plan(kBase);
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->reason(), SleepReason::Regular);
    EXPECT_EQ(*p->wakeAtUs(), kBase + 2'000'000);
    EXPECT_TRUE(p->motion());            // Guard wakes on motion
    EXPECT_TRUE(p->pmu());
}

TEST(RegularPlanner, NoPlanWhenDeadlineTooSoon) {
    Fix f;
    f.timers.next = kBase + 300'000;     // 0.3 s < kMinSleepUs
    EXPECT_FALSE(f.planner.plan(kBase).has_value());
}

TEST(RegularPlanner, PlanWithoutDeadlineWakesOnlyOnPmu) {
    Fix f;
    auto p = f.planner.plan(kBase);
    ASSERT_TRUE(p.has_value());
    EXPECT_FALSE(p->wakeAtUs().has_value());  // only the PMU wakes (H9)
}

TEST(RegularPlanner, BlockedByPortsBusyOrPolicy) {
    {
        Fix f; f.ports.preload(Event::createMotionStarted());
        EXPECT_FALSE(f.planner.plan(kBase).has_value());
    }
    {
        Fix f;
        HostLock sLock;
        TestSource s{f.rig.deps, sLock}; s.start({});
        bool planned = true;
        s.run(OperationKind::KeySearch, 1'000'000, [&](OpToken) { planned = f.planner.plan(kBase).has_value(); });
        EXPECT_FALSE(planned);
    }
    {
        Fix f; f.machine.st = State::Check;   // policy forbids deep sleep
        EXPECT_FALSE(f.planner.plan(kBase).has_value());
    }
}

TEST(RegularPlanner, SetupSleepsOnlyOffExternalPower) {
    Fix f;
    f.machine.st = State::Setup;
    f.power.external = true;             // plugged: stays awake, advertises BLE (G5)
    EXPECT_FALSE(f.planner.plan(kBase).has_value());
    f.power.external = false;            // off power: deep sleep, PMU wakes
    EXPECT_TRUE(f.planner.plan(kBase).has_value());
}

// Busy is read BEFORE the deadline (I6): a source arms while busy, so a deadline
// read after "not busy" already includes that arm.
TEST(RegularPlanner, BusyIsReadBeforeTheDeadline) {
    Fix f;
    bool busyReadFirst = false;
    HostLock sLock;
    TestSource s{f.rig.deps, sLock}; s.start({});
    f.timers.onRead = [&] { busyReadFirst = true; };
    s.run(OperationKind::BatteryCheck, 1'000'000, [&](OpToken) { f.planner.plan(kBase); });
    EXPECT_FALSE(busyReadFirst);         // busy stopped it before the deadline was read
}

// J14: a moment only when the deadline's closeness alone blocks sleep.
TEST(RegularPlanner, MomentOnlyWhenOnlyCloseDeadlineBlocks) {
    Fix f;
    f.timers.next = kBase + 300'000;
    ASSERT_TRUE(f.planner.nextCheckTimeout(kBase).has_value());
    EXPECT_EQ(*f.planner.nextCheckTimeout(kBase), kBase + 300'000);

    f.timers.next = kBase + 5'000'000;   // far: the plan would sleep, no moment needed
    EXPECT_FALSE(f.planner.nextCheckTimeout(kBase).has_value());
}

// J14: a notified, untaken job keeps the deadline in the past while its owner is
// busy with another operation for minutes. No moment -> no tick-rate spinning;
// the end of the operation rings the loop (J4).
TEST(RegularPlanner, NoMomentWhileSomethingBusy) {
    Fix f;
    f.timers.next = kBase - 1;           // in the past
    HostLock ownerLock;
    TestSource owner{f.rig.deps, ownerLock}; owner.start({});
    std::optional<uint64_t> moment = 0;
    owner.run(OperationKind::Session, 120'000'000, [&](OpToken) { moment = f.planner.nextCheckTimeout(kBase); });
    EXPECT_FALSE(moment.has_value());
}

TEST(RegularPlanner, NoMomentWhenPortsOrPolicyBlock) {
    {
        Fix f; f.timers.next = kBase; f.ports.preload(Event::createTamperA());
        EXPECT_FALSE(f.planner.nextCheckTimeout(kBase).has_value());
    }
    {
        Fix f; f.timers.next = kBase; f.machine.st = State::Trip;
        EXPECT_FALSE(f.planner.nextCheckTimeout(kBase).has_value());
    }
}
