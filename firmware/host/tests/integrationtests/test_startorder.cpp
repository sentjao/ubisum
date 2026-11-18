// The start order of the core, as CoreAssembly::start() runs it on the board
// and in every assembly test. The order is read from the steps the rig's
// fakes tell while the core starts.
#include "assembly/Assembly.h"
#include "assembly/RigTime.h"
#include "assembly/World.h"
#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

constexpr uint64_t kBatteryPeriodUs = 300 * kAsmSec;

using Steps = std::vector<std::string>;

Assembly::Options batteryJob() {
    Assembly::Options o;
    o.batteryPeriodUs = kBatteryPeriodUs;
    o.armBatteryOnReset = true;   // the power service arms its job on the reset path
    return o;
}

}  // namespace

// A new device: the facts of the start are read first. The fault record is
// empty, so it begins a new life before anything that may record a fault
// starts: the crash guard is the first. The services start in the given
// order; the machine comes last.
TEST(StartOrder, FactsThenFaultRecordThenCrashGuardThenServicesThenMachine) {
    World w;
    Assembly a{w, Assembly::fresh(), {}};
    EXPECT_EQ(a.startSteps, (Steps{"start facts read", "fault record: new life", "crash counter read",
                                   "battery service started", "key search started",
                                   "machine started from the snapshot"}));
}

// A wake from deep sleep with the battery job overdue: the timer service hands
// the job to its owner only after every service has started, and before the
// machine starts.
TEST(StartOrder, TimerServiceAfterTheServicesAndBeforeTheMachine) {
    World w;
    {
        Assembly a{w, Assembly::resetInfo(ResetReason::PowerOn), batteryJob()};
        ASSERT_TRUE(a.ts.nextDeadline().has_value());   // the battery job: the only deadline
    }
    w.clock.now += kBatteryPeriodUs + kAsmSec;   // asleep past the job's deadline

    Assembly b{w, Assembly::deepSleepWake(), batteryJob()};
    EXPECT_EQ(b.startSteps, (Steps{"start facts read", "crash counter read", "battery service started",
                                   "key search started", "battery job handed over",
                                   "machine started from the snapshot"}));
}

// The third panic in a row: the start ends in safe mode before any service or
// the machine starts. The facts are in the log first; the radio is switched
// off; the count is written before the branch; the forced-sleep mark is set.
TEST(StartOrder, ThirdFaultInARowEndsTheStartInSafeMode) {
    World w;
    for (int i = 0; i < 2; ++i)
    {
        w.loseRtc();
        Assembly a{w, Assembly::resetInfo(ResetReason::Panic), {}};
        ASSERT_FALSE(a.startPlan.has_value());
    }
    w.loseRtc();
    Assembly a{w, Assembly::resetInfo(ResetReason::Panic), {}};
    ASSERT_TRUE(a.startPlan.has_value());
    EXPECT_EQ(a.startPlan->reason(), SleepReason::SafeMode);
    EXPECT_EQ(a.startPlan->wakeAtUs(), w.clock.now + forcedBackoffUs(0));
    EXPECT_EQ(a.startSteps, (Steps{"start facts read", "crash counter read"}));   // the record kept its life
    EXPECT_EQ(a.radio.forceOffCount, 1);
    EXPECT_TRUE(w.forcedSleep.mark);
    EXPECT_EQ(w.forcedSleep.backoffStep, 0);   // the ladder of forced sleeps is not touched
    EXPECT_EQ(a.faults.count(FaultKind::SafeMode), 1);
    EXPECT_EQ(a.faults.lastDetail(FaultKind::SafeMode), 3);
    ASSERT_TRUE(w.crashCounter.stored.has_value());
    EXPECT_EQ(w.crashCounter.stored->faultsInRow, 3);
    ASSERT_FALSE(a.log.lines.empty());
    EXPECT_NE(a.log.lines.front().find("reason Panic"), std::string::npos) << a.log.lines.front();
}

// The wake after the safe-mode pause is the recovery path: one normal attempt,
// the mark taken off, the count kept.
TEST(StartOrder, WakeAfterSafeModeIsANormalAttempt) {
    World w;
    for (int i = 0; i < 3; ++i)
    {
        w.loseRtc();
        Assembly a{w, Assembly::resetInfo(ResetReason::Panic), {}};
    }
    ASSERT_TRUE(w.forcedSleep.mark);

    Assembly b{w, Assembly::deepSleepWake(), {}};
    EXPECT_FALSE(b.startPlan.has_value());
    EXPECT_EQ(b.core.startFacts().resetReason, ResetReason::ForcedSleep);
    EXPECT_FALSE(w.forcedSleep.mark);
    EXPECT_EQ(b.core.crashGuard().faultsInRow(), 3);
    EXPECT_EQ(b.startSteps.back(), "machine started from the snapshot");
}

// Faults recorded during the start of the recovery path go with the HELLO:
// the flag of the fault port is taken off, no report is armed. The urgent one
// as well: the HELLO goes in this very start.
TEST(StartOrder, FaultsOfARecoveryStartGoWithHello) {
    World w;
    w.crashCounter.failWrites = 100;   // the count cannot be written: an urgent fault
    Assembly a{w, Assembly::resetInfo(ResetReason::Watchdog), {}};
    EXPECT_EQ(a.faults.count(FaultKind::WatchdogReset), 1);
    EXPECT_EQ(a.faults.count(FaultKind::StorageWriteFailed), 1);
    EXPECT_FALSE(a.faultPort.nonEmpty());
    EXPECT_TRUE(a.recorder.hasOutstandingRows());
}

// After an ordinary deep sleep the flag stays: an urgent fault of the start
// is reported in this wake.
TEST(StartOrder, UrgentFaultOfADeepSleepWakeIsReported) {
    World w;
    {
        w.loseRtc();
        Assembly a{w, Assembly::resetInfo(ResetReason::Panic), {}};
        a.toGuard();
    }
    w.crashCounter.failWrites = 100;   // the count goes back to 0 and cannot be written
    Assembly b{w, Assembly::deepSleepWake(), {}};
    EXPECT_EQ(b.faults.count(FaultKind::StorageWriteFailed), 1);
    EXPECT_TRUE(b.faultPort.nonEmpty());
    b.settle();
    EXPECT_GE(b.countOf(MessageType::FaultReport), 1);
}

// A fault loop: every normal attempt after a safe-mode pause panics again.
// Each panic is a reset, which RTC memory does not survive; the pause still
// grows, as it comes from the count in flash.
TEST(StartOrder, SafeModePauseGrowsThroughTheResetsOfAFaultLoop) {
    World w;
    for (int i = 0; i < 2; ++i)
    {
        w.loseRtc();
        Assembly a{w, Assembly::resetInfo(ResetReason::Panic), {}};
    }
    for (uint8_t step = 0; step < kForcedBackoffCount + 1; ++step)
    {
        w.loseRtc();
        {
            Assembly a{w, Assembly::resetInfo(ResetReason::Panic), {}};
            ASSERT_TRUE(a.startPlan.has_value());
            EXPECT_EQ(a.startPlan->wakeAtUs(), w.clock.now + forcedBackoffUs(step)) << "step " << int(step);
            w.clock.now = *a.startPlan->wakeAtUs();
        }
        Assembly attempt{w, Assembly::deepSleepWake(), {}};   // the wake: one normal attempt
        ASSERT_FALSE(attempt.startPlan.has_value());
    }
}
