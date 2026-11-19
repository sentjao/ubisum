// The real pieces together, as app_main wires them (event loop spec 6, 11.7,
// 15 "composition root"), now with the real StateMachine (part II, A5b):
// assembly/Assembly.h. DISCHARGED on the charger, a battery check every 5 minutes
// (decisions F9, I4, J1, J2, J4, J14).
#include "assembly/Assembly.h"
#include "assembly/RigTime.h"
#include "assembly/World.h"
#include <gtest/gtest.h>
#include <memory>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

constexpr uint64_t kSec = kAsmSec;
constexpr uint64_t kPeriod = 300 * kSec;

Assembly::Options onCharger() {
    Assembly::Options o;
    o.batteryPeriodUs = kPeriod;
    o.externalPower = true;        // on the charger
    o.armBatteryOnRecovery = true;    // the power service arms its job on the recovery path
    return o;
}

// A bound device ran its battery down: Guard, Depleted, asleep. Then it died
// completely, and RTC memory went with it; NVS keeps Guard/Depleted.
void dischargedAndDead(World& w) {
    {
        Assembly a{w, Assembly::fresh(), {}};
        a.toGuard();
        a.post(Event::createBatteryReserve());
        a.settle();
        ASSERT_EQ(a.sm.powerMode(), PowerMode::Depleted);
    }
    w.clock.now += 3600 * kSec;
    w.loseRtc();
}

}  // namespace

TEST(Composition, DischargedOnChargerChecksEveryFiveMinutes) {
    World w;
    dischargedAndDead(w);
    const uint64_t t0 = w.clock.now;

    // Charger connected at 0 % -> cold start (reset path). The machine stays
    // Depleted with no timer; the only deadline is the battery job: deep
    // sleep until it.
    {
        auto a = std::make_unique<Assembly>(w, Assembly::resetInfo(ResetReason::PowerOn), onCharger());
        const std::optional<SleepPlan> p1 = a->settle();
        a->expectPosition(State::Guard, Movement::Stopped);
        EXPECT_EQ(a->sm.powerMode(), PowerMode::Depleted);
        ASSERT_TRUE(p1.has_value());
        ASSERT_EQ(p1->reason(), SleepReason::Regular);
        EXPECT_EQ(*p1->wakeAtUs(), t0 + kPeriod);
        EXPECT_TRUE(a->last.closeAndCheck(*p1));     // asleep; RAM is gone
    }

    // RTC wake at the deadline: start() lays the job out to its owner; the
    // expired, untaken entry blocks sleep and gives the wait its moment (J14);
    // the service task runs the job while the loop waits; the end of the
    // operation rings (J4); the next pass plans the sleep to the next period.
    w.clock.now = t0 + kPeriod;
    auto a = std::make_unique<Assembly>(w, Assembly::deepSleepWake(), onCharger());
    EXPECT_TRUE(a->battery.order);
    const std::optional<SleepPlan> p2 = a->run(std::nullopt);
    EXPECT_EQ(a->battery.measurements, 1);
    ASSERT_TRUE(p2.has_value());
    ASSERT_EQ(p2->reason(), SleepReason::Regular);
    EXPECT_EQ(*p2->wakeAtUs(), t0 + 2 * kPeriod);
    EXPECT_EQ(a->fakeWake.waits.size(), 1u);        // one wait, no tick-rate spinning
    EXPECT_TRUE(a->last.closeAndCheck(*p2));
    EXPECT_EQ(a->faults.records.size(), 0u);
    EXPECT_EQ(a->sm.powerMode(), PowerMode::Depleted);
}

// The power service's job falls due at the moment the sleep is planned for.
// Closing the gate for that sleep leaves the job's entry untouched in the
// timer table (RTC memory), and the plan wakes at its deadline, so the next
// start hands the job to its owner again. The rest of the story is covered
// elsewhere: an operation that comes after the gate closed waits there
// without touching its fact (SleepGateThreads.OperationAfterCloseWaitsUntilOpen),
// and a woken device runs the job (DischargedOnChargerChecksEveryFiveMinutes).
TEST(Composition, ClosedGateLeavesTheJobEntryForTheWake) {
    World w;
    dischargedAndDead(w);
    const uint64_t t0 = w.clock.now;
    auto a = std::make_unique<Assembly>(w, Assembly::resetInfo(ResetReason::PowerOn), onCharger());
    const std::optional<SleepPlan> p = a->settle();
    ASSERT_TRUE(p.has_value());
    ASSERT_TRUE(a->last.closeAndCheck(*p));          // gate closed, going to sleep
    EXPECT_TRUE(a->gate.isClosed());
    // The entry is untouched in the table; after the reboot start() lays it out.
    EXPECT_EQ(*a->ts.nextDeadline(), t0 + kPeriod);
    EXPECT_EQ(*p->wakeAtUs(), t0 + kPeriod);
}
