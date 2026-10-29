// The start order of the core, as CoreAssembly::start() runs it on the board
// and in every assembly test. The order is read from the steps the rig's
// fakes tell while the core starts.
#include "AssemblyRig.h"
#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace ubisum;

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

// A new device: the fault record is empty, so it begins a new life before
// anything that may record a fault starts. The services start in the given
// order; the machine comes last.
TEST(StartOrder, FaultRecordFirstThenServicesThenMachine) {
    World w;
    Assembly a{w, Assembly::fresh(), {}};
    EXPECT_EQ(a.startSteps, (Steps{"fault record: new life", "battery service started", "key search started",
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
    EXPECT_EQ(b.startSteps, (Steps{"battery service started", "key search started", "battery job handed over",
                                   "machine started from the snapshot"}));
}
