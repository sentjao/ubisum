#include "core/loop/ForcedSleepPlanner.h"
#include "core/loop/LoopConfig.h"
#include "core/loop/OpToken.h"
#include "loop/ActivityRig.h"
#include "loop/FakeExternalPower.h"
#include "loop/FakeMachine.h"
#include "loop/HostLock.h"
#include "loop/TestSource.h"
#include <gtest/gtest.h>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {
struct Fix {
    ActivityRig rig;
    ActivityRegistry& reg = rig.reg;
    FakeMachine machine;
    FakeExternalPower power;
    ForcedSleepData fsd;
    ForcedSleepState forced{fsd};
    ForcedSleepPlanner planner{machine, power, reg, forced};
};
}  // namespace

TEST(ForcedPlanner, IdleLimitInGuard) {
    Fix f;
    f.machine.st = State::Guard;
    EXPECT_FALSE(f.planner.plan(0).has_value());        // first call: set marks
    auto p = f.planner.plan(kMaxIdleUs);
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->reason(), SleepReason::Forced);
    EXPECT_EQ(p->forcedCause(), ForcedCause::IdleLimit);
    EXPECT_EQ(*p->wakeAtUs(), kMaxIdleUs + kForcedBackoffUs[0]);
    EXPECT_TRUE(p->pmu());
    EXPECT_FALSE(p->motion());
}

TEST(ForcedPlanner, AwakeInPositionWhileBusy) {
    Fix f;
    f.machine.st = State::Guard;
    HostLock busyLock;
    TestSource busy{f.rig.deps, busyLock};
    busy.start({});
    busy.run(OperationKind::Session, /*guard*/ 1'000'000'000'000ULL, [&](OpToken) {  // far off
        EXPECT_FALSE(f.planner.plan(0).has_value());
        auto p = f.planner.plan(kMaxAwakeInPositionUs);
        ASSERT_TRUE(p.has_value());
        EXPECT_EQ(p->forcedCause(), ForcedCause::AwakeInPositionLimit);
    });
}

// A5b finding N1: a trip with nothing busy is not idle time of the Guard
// that follows it. The idle count starts at the entry into Guard.
TEST(ForcedPlanner, IdleDoesNotCarryIntoANewPosition) {
    Fix f;
    f.machine.st = State::Trip;                       // no idle limit here
    f.machine.mv = Movement::Moving;
    EXPECT_FALSE(f.planner.plan(0).has_value());
    EXPECT_FALSE(f.planner.plan(25'000'000).has_value());
    f.machine.st = State::Guard;                      // Autosleep: Guard at 25 s
    f.machine.mv = Movement::Stopped;
    EXPECT_FALSE(f.planner.plan(25'000'000).has_value()) << "the trip counted as idle";
    EXPECT_EQ(f.planner.nextCheckTimeout(25'000'000), 25'000'000 + kMaxIdleUs);
    EXPECT_FALSE(f.planner.plan(25'000'000 + kMaxIdleUs - 1).has_value());
    auto p = f.planner.plan(25'000'000 + kMaxIdleUs);
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->forcedCause(), ForcedCause::IdleLimit);
}

// The same for the ceiling in the position: a 31-minute trip in one wake-up,
// then Guard -- the ceiling counts from the entry into Guard, not from the boot.
TEST(ForcedPlanner, InPositionCeilingCountsFromTheEntryHere) {
    Fix f;
    f.machine.st = State::Trip;
    f.machine.mv = Movement::Moving;
    EXPECT_FALSE(f.planner.plan(0).has_value());
    const uint64_t entered = 31ULL * 60 * 1'000'000;
    EXPECT_FALSE(f.planner.plan(entered).has_value());
    HostLock busyLock;
    TestSource busy{f.rig.deps, busyLock};           // busy: the idle limit stays out of it
    busy.start({});
    busy.run(OperationKind::Session, /*guard*/ 1'000'000'000'000ULL, [&](OpToken) {
        f.machine.st = State::Guard;
        f.machine.mv = Movement::Stopped;
        EXPECT_FALSE(f.planner.plan(entered).has_value()) << "the trip counted against the ceiling";
        EXPECT_FALSE(f.planner.plan(entered + kMaxAwakeInPositionUs - 1).has_value());
        auto p = f.planner.plan(entered + kMaxAwakeInPositionUs);
        ASSERT_TRUE(p.has_value());
        EXPECT_EQ(p->forcedCause(), ForcedCause::AwakeInPositionLimit);
    });
}

// A2b review, R5-1: Setup on the charger has no limits (decision G5); taken
// off it, the sleeping limits apply -- counted from that moment, not from the
// entry into Setup. Otherwise five minutes on the charger are "idle" at once.
TEST(ForcedPlanner, SetupOffTheChargerCountsFromThatMoment)
{
    Fix f;
    f.machine.st = State::Setup;
    f.power.external = true;
    EXPECT_FALSE(f.planner.plan(0).has_value());
    const uint64_t unplugged = 5ULL * 60 * 1'000'000;
    EXPECT_FALSE(f.planner.plan(unplugged).has_value()) << "no limits on the charger";
    f.power.external = false;
    EXPECT_FALSE(f.planner.plan(unplugged).has_value()) << "the charger time counted as idle";
    EXPECT_FALSE(f.planner.plan(unplugged + kMaxIdleUs - 1).has_value());
    auto p = f.planner.plan(unplugged + kMaxIdleUs);
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->forcedCause(), ForcedCause::IdleLimit);
}

// The charger is pulled by another task between two reads of one pass. The
// pass keeps the limits it started with: no limit that never applied meets a
// count that was not restarted for it. The next pass restarts the count.
TEST(ForcedPlanner, UnplugBetweenTwoReadsOfOnePassIsSeenNextPass)
{
    Fix f;
    f.machine.st = State::Setup;
    f.power.external = true;
    EXPECT_FALSE(f.planner.plan(0).has_value());
    const uint64_t later = 31ULL * 60 * 1'000'000;   // past the 30 min ceiling
    // A second read in the same pass would already see the charger gone.
    int reads = 0;
    f.power.onRead = [&] {
        if (++reads == 2)
        {
            f.power.external = false;
        }
    };
    EXPECT_FALSE(f.planner.plan(later).has_value()) << "limits read twice in one pass";
    const auto wait = f.planner.nextCheckTimeout(later);
    EXPECT_FALSE(wait.has_value() && *wait <= later) << "a limit of the next pass, already due";
    f.power.onRead = nullptr;
    f.power.external = false;   // it was pulled during that pass, after its one read
    EXPECT_FALSE(f.planner.plan(later).has_value()) << "the next pass must restart the count";
    EXPECT_FALSE(f.planner.plan(later + kMaxIdleUs - 1).has_value());
    auto p = f.planner.plan(later + kMaxIdleUs);
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->forcedCause(), ForcedCause::IdleLimit);
}

// The charger changes no limit in Guard: it starts nothing over.
TEST(ForcedPlanner, ChargerInGuardStartsNothingOver)
{
    Fix f;
    f.machine.st = State::Guard;
    EXPECT_FALSE(f.planner.plan(0).has_value());
    f.power.external = true;
    EXPECT_FALSE(f.planner.plan(kMaxIdleUs - 1).has_value());
    auto p = f.planner.plan(kMaxIdleUs);
    ASSERT_TRUE(p.has_value()) << "plugging the charger restarted the idle count";
    EXPECT_EQ(p->forcedCause(), ForcedCause::IdleLimit);
}

TEST(ForcedPlanner, StateDurationInCheck) {
    Fix f;
    f.machine.st = State::Check;
    EXPECT_FALSE(f.planner.plan(0).has_value());
    auto p = f.planner.plan(kCheckStateDurationUs);
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->forcedCause(), ForcedCause::StateDurationLimit);
}

TEST(ForcedPlanner, StateChangeResetsStateDuration) {
    Fix f;
    f.machine.st = State::Check;
    EXPECT_FALSE(f.planner.plan(0).has_value());
    f.machine.st = State::Trip;                       // no limits
    EXPECT_FALSE(f.planner.plan(10'000'000).has_value());
    f.machine.st = State::Check;                      // re-enter: clock restarts at 70 s
    EXPECT_FALSE(f.planner.plan(70'000'000).has_value());
    // 50 s into the fresh Check window: below the 60 s limit, so no plan.
    EXPECT_FALSE(f.planner.plan(120'000'000).has_value());
}

TEST(ForcedPlanner, StuckOperationBecomesForced) {
    Fix f;
    f.machine.st = State::Trip;                       // Trip has no awake limits
    HostLock sLock;
    TestSource s{f.rig.deps, sLock};
    s.start({});
    s.run(OperationKind::CellScan, 100, [&](OpToken) {
        f.reg.checkGuards(100);                       // marks timed out
        auto p = f.planner.plan(100 + kOperationGraceUs);
        ASSERT_TRUE(p.has_value());
        EXPECT_EQ(p->forcedCause(), ForcedCause::OperationStuck);
    });
}

TEST(ForcedPlanner, PlanIsReadOnly) {
    Fix f;
    f.machine.st = State::Guard;
    HostLock sLock;
    TestSource s{f.rig.deps, sLock};
    s.start({});
    s.run(OperationKind::KeySearch, 100, [&](OpToken) {
        f.planner.plan(1000);       // past the operation's deadline
        f.planner.plan(1000);
    });
    EXPECT_EQ(s.timeoutCount, 0);   // the planner never acts (decision G13)
    EXPECT_EQ(f.rig.faults.records.size(), 0u);
}

TEST(ForcedPlanner, NextCheckTimeoutReportsIdleAndGrace) {
    Fix f;
    f.machine.st = State::Guard;
    f.planner.plan(0);              // marks: wakeStart=0, idleSince=0
    auto t = f.planner.nextCheckTimeout(0);
    ASSERT_TRUE(t.has_value());
    EXPECT_EQ(*t, kMaxIdleUs);      // idle is the nearest limit in Guard
}

// After the warning the wait goes to the end of the grace, not tick by tick
// through the 5 s window (K10).
TEST(ForcedPlanner, WarnedOperationWaitsForGraceEnd) {
    Fix f;
    f.machine.st = State::Trip;                       // no awake limits
    HostLock sLock;
    TestSource s{f.rig.deps, sLock};
    s.start({});
    s.run(OperationKind::CellScan, 100, [&](OpToken) {
        f.reg.checkGuards(100);
        f.planner.plan(200);
        EXPECT_EQ(*f.planner.nextCheckTimeout(200), 100 + kOperationGraceUs);
    });
}
