// The real pieces together, as app_main wires them (event loop spec 6, 11.7,
// 15 "composition root"): EventLoop + PortSet + TimerService + both planners +
// LastSleepCheck + a job owner. DISCHARGED on the charger, a battery check every
// 5 minutes (decisions F9, I4, J1, J2, J4, J14).
#include "core/loop/EventLoop.h"
#include "core/loop/EventPorts.h"
#include "core/loop/ForcedSleepPlanner.h"
#include "core/loop/LastSleepCheck.h"
#include "core/loop/RegularSleepPlanner.h"
#include "core/loop/TimerService.h"
#include "LoopFakes.h"
#include <gtest/gtest.h>

using namespace ubisum;

namespace {

constexpr uint64_t kSec = 1'000'000;
constexpr uint64_t kPeriod = 300 * kSec;

class PowerService : public TestSource, public IServiceTimerSink {
public:
    PowerService(const ActivityDeps& deps, ILock& lock, IServiceTimers& timers)
        : TestSource(deps, lock), timers_(timers)
    {
    }
    bool order = false;   // the order bit (spec 5.8 p.8)
    int  measurements = 0;
    void onServiceTimerDue(ServiceTimer) override { order = true; }
    void serviceTask() {
        if (!order) return;
        order = false;
        run(OperationKind::BatteryCheck, 10 * kSec, [&](OpToken) {
            if (!timers_.consume(ServiceTimer::BatteryCheck)) return;
            ++measurements;
            timers_.arm(ServiceTimer::BatteryCheck, kPeriod);
        });
    }
private:
    IServiceTimers& timers_;
};

// One life of app_main. The RTC table is passed in: it survives a deep sleep,
// RAM (everything here) does not.
struct App {
    ActivityRig r;
    TimerTableData& data;
    HostLock lock;
    FakeAlarm alarm;
    FakePortLock plock;
    TypeSetPort tport{plock};
    TimerService ts{TimerServiceDeps{data, lock, alarm, tport, r.wake, r.clock, r.faults, r.faults, r.tasks}};
    TimerEventPort timerPort{tport};
    PortSet ports;
    FakeMachine machine;
    FakePowerStatus power;
    MachineConfig cfg;
    ForcedSleepData fsd;
    ForcedSleepState forcedState{fsd};
    ForcedSleepPlanner forced{machine, power, r.reg, forcedState, cfg};
    RegularSleepPlanner regular{ports, r.reg, machine, power, ts};
    FakeWatchdog wd;
    FakeBreadcrumb crumb;
    FakeRadioPower radio;
    EventLoop loop{EventLoopDeps{r.wake, ports, ts, machine, r.reg, forced, regular, r.clock,
                                 wd, crumb, r.faults, radio, forcedState}};
    LastSleepCheck last{r.gate, r.reg, ports, ts, r.clock};
    HostLock powerLock;
    PowerService power_{r.deps, powerLock, ts};

    App(TimerTableData& rtc, uint64_t nowUs, bool resetPath) : data(rtc) {
        r.clock.now = nowUs;
        ports.add(timerPort);
        machine.st = State::Guard;
        machine.pw = PowerMode::Depleted;   // DISCHARGED: deep sleep allowed, sensor off
        power.external = true;              // on the charger
        ts.bindOwner(ServiceTimer::BatteryCheck, power_, power_);
        if (resetPath) ts.clearOnResetPath();   // reset path: the table is empty (spec 6 step 7)
        power_.start();                     // services first ...
        if (resetPath) ts.arm(ServiceTimer::BatteryCheck, kPeriod);  // ... the power service arms its job
        ts.start();                         // ... the timer service last (J10)
    }
};

}  // namespace

TEST(Composition, DischargedOnChargerChecksEveryFiveMinutes) {
    TimerTableData rtc;

    // Charger connected at 0 % -> cold start (reset path). Nothing to do yet:
    // deep sleep until the job.
    {
        App a{rtc, 0, /*resetPath*/ true};
        SleepPlan p1 = a.loop.runUntilSleep();
        ASSERT_EQ(p1.reason(), SleepReason::Regular);
        EXPECT_EQ(*p1.wakeAtUs(), kPeriod);
        EXPECT_TRUE(a.last.closeAndCheck(p1));     // asleep; RAM is gone
    }

    // RTC wake at the deadline: start() lays the job out to its owner; the
    // expired, untaken entry blocks sleep and gives the wait its moment (J14);
    // the service task runs the job while the loop waits; the end of the
    // operation rings (J4); the next pass plans the sleep to the next period.
    App a{rtc, kPeriod, /*resetPath*/ false};
    EXPECT_TRUE(a.power_.order);
    a.r.wake.onWait = [&] { a.power_.serviceTask(); };
    SleepPlan p2 = a.loop.runUntilSleep();
    EXPECT_EQ(a.power_.measurements, 1);
    ASSERT_EQ(p2.reason(), SleepReason::Regular);
    EXPECT_EQ(*p2.wakeAtUs(), 2 * kPeriod);
    EXPECT_EQ(a.r.wake.waits.size(), 1u);          // one wait, no tick-rate spinning
    EXPECT_TRUE(a.last.closeAndCheck(p2));
    EXPECT_EQ(a.r.faults.records.size(), 0u);
}

// J1: the job's alarm fires right after the plan; the service task comes after
// close() and waits at the gate WITHOUT consuming -- the entry stays in RTC and
// the sleep is planned for exactly that deadline, so it wakes at once: one extra
// boot, nothing lost.
TEST(Composition, JobAfterGateClosedIsNotLost) {
    TimerTableData rtc;
    App a{rtc, 0, true};
    SleepPlan p = a.loop.runUntilSleep();
    ASSERT_TRUE(a.last.closeAndCheck(p));          // gate closed, going to sleep
    EXPECT_TRUE(a.r.gate.isClosed());
    // The entry is untouched in the table; after the reboot start() lays it out.
    EXPECT_EQ(*a.ts.nextDeadline(), kPeriod);
    EXPECT_EQ(*p.wakeAtUs(), kPeriod);
}
