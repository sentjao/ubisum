// Stories of the loop and the machine together that no business process
// names, but where the two can disagree: a second alarm for one deadline, a
// deadline re-armed to 0, a wake-up late past a deadline, a reset or Depleted
// while a notice waits in the timer port, a ride longer than the awake
// ceiling, and a forced sleep with an event still in a port.
#include "AssemblyRig.h"
#include <gtest/gtest.h>

#include <memory>
#include <optional>

using namespace ubisum;

namespace {

constexpr uint64_t kMinute = 60 * kAsmSec;

std::unique_ptr<Assembly> boot(World& w, StartInfo info = Assembly::fresh(), Assembly::Options o = {})
{
    return std::make_unique<Assembly>(w, info, o);
}

uint64_t heartbeatDeadline(const World& w)
{
    return w.rtc.entries[entryId(TimerType::Heartbeat)].deadlineUs;
}

// A ride: every key check finds the owner's token.
void ride(Assembly& a, uint64_t forUs)
{
    const uint64_t until = a.w.clock.now + forUs;
    while (a.w.clock.now < until)
    {
        a.advance(60);
        if (a.sm.state() == State::Check)
        {
            a.auth.answerFound();
            a.settle();
        }
        ASSERT_EQ(a.sm.state(), State::Trip) << "the owner's key was not found";
    }
}

}  // namespace

// The alarm rings twice for one deadline (the esp_timer task and a late
// wake-up): one notice in the port, one HEARTBEAT.
TEST(LoopStory, SecondAlarmForOneDeadlineIsNotASecondNotice)
{
    World w;
    auto a = boot(w);
    a->toGuard();
    const int beats = a->countOf(MessageType::Heartbeat);
    ASSERT_TRUE(a->makeDue(TimerType::Heartbeat));
    a->ts.onAlarm();
    a->ts.onAlarm();
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::Heartbeat), beats + 1);
    EXPECT_EQ(a->timerTap[TimerType::Heartbeat], 1);

    a->ts.onAlarm();   // after the handling: the entry lies 12 hours ahead
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::Heartbeat), beats + 1);
    a->expectNothingDueLeft();
}

// A re-arm to 0 is a new arming, not a repeat of the old one: handled again.
TEST(LoopStory, RearmToZeroIsHandledAgain)
{
    World w;
    auto a = boot(w);
    a->toGuard();
    const int beats = a->countOf(MessageType::Heartbeat);
    ASSERT_TRUE(a->makeDue(TimerType::Heartbeat));
    a->settle();
    ASSERT_TRUE(a->makeDue(TimerType::Heartbeat));
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::Heartbeat), beats + 2);
    EXPECT_EQ(a->timerTap[TimerType::Heartbeat], 2);
    a->expectNothingDueLeft();
}

// The device wakes ten minutes past the deadline (the motion sensor woke it
// later, or the RTC drifted). The expired entry comes back from RTC memory:
// one HEARTBEAT, the next a full interval from now, nothing due left behind.
TEST(LoopStory, ExpiredEntryIsRestoredAfterALateWake)
{
    World w;
    std::optional<SleepPlan> p;
    {
        auto a = boot(w);
        a->toGuard();
        p = a->settle();
        ASSERT_TRUE(p.has_value());
        ASSERT_TRUE(p->wakeAtUs().has_value());
        ASSERT_TRUE(a->last.closeAndCheck(*p));
    }
    const int beats = w.outbox.countOf(MessageType::Heartbeat);
    w.clock.now = *p->wakeAtUs() + 10 * kMinute;
    auto b = boot(w, Assembly::deepSleepWake());
    b->settle();
    EXPECT_EQ(w.outbox.countOf(MessageType::Heartbeat), beats + 1);
    EXPECT_EQ(heartbeatDeadline(w), w.clock.now + FakeCommPolicy::kHeartbeatUs);
    b->expectNothingDueLeft();
    EXPECT_EQ(b->faults.count(FaultKind::StaleTimerEntry), 0);
}

// In an incident the HEARTBEAT notice waits in the timer port; the battery
// reaches reserve first (its port comes earlier in the walk). Depleted cancels
// every timer: the notice is stale. After recovery HELLO is the telemetry --
// no HEARTBEAT right behind it.
TEST(LoopStory, DepletedWhileAHeartbeatNoticeWaitsInIncident)
{
    World w;
    auto a = boot(w);
    a->toIncidentStopped1Min();
    const int beats = a->countOf(MessageType::Heartbeat);
    ASSERT_TRUE(a->makeDue(TimerType::Heartbeat));
    a->post(Event::batteryReserve());
    a->settle();
    ASSERT_EQ(a->sm.powerMode(), PowerMode::Depleted);
    EXPECT_EQ(a->countOf(MessageType::Heartbeat), beats) << "no radio in Depleted";

    a->post(Event::batteryRecovered());
    a->settle();
    a->expectPosition(State::Incident, Movement::Stopped1Min);
    EXPECT_EQ(heartbeatDeadline(w), w.clock.now + FakeCommPolicy::kHeartbeatUs);
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::Heartbeat), beats) << "a HEARTBEAT right after the HELLO";
}

// The same in an incident, with a reset instead: the notice dies with the RAM,
// the RTC table with the reset; HELLO, a full interval, no HEARTBEAT behind it.
TEST(LoopStory, ResetWhileAHeartbeatNoticeWaitsInIncident)
{
    World w;
    {
        auto a = boot(w);
        a->toIncidentStopped1Min();
        ASSERT_TRUE(a->makeDue(TimerType::Heartbeat));
    }
    const int beats = w.outbox.countOf(MessageType::Heartbeat);
    const int hellos = w.outbox.countOf(MessageType::Hello);
    w.loseRtc();
    auto b = boot(w, Assembly::resetInfo(ResetReason::Brownout));
    b->settle();
    b->expectPosition(State::Incident, Movement::Stopped1Min);
    EXPECT_EQ(w.outbox.countOf(MessageType::Hello), hellos + 1);
    EXPECT_EQ(heartbeatDeadline(w), w.clock.now + FakeCommPolicy::kHeartbeatUs);
    b->settle();
    EXPECT_EQ(w.outbox.countOf(MessageType::Heartbeat), beats);
}

// A ride longer than the awake ceiling of a sleeping position. Trip has no
// ceiling; Guard has one -- and its count starts at the entry into Guard, not
// at the start of the ride: the end of the trip is a regular sleep.
TEST(LoopStory, LongTripEndsInARegularSleep)
{
    World w;
    auto a = boot(w);
    a->toTripMoving();
    ride(*a, kMaxAwakeInPositionUs + 5 * kMinute);
    a->post(Event::motionStopped());
    a->settle();
    a->advance(61);
    a->expectPosition(State::Guard, Movement::Stopped);
    const std::optional<SleepPlan> p = a->settle();
    ASSERT_TRUE(p.has_value());
    ASSERT_EQ(p->reason(), SleepReason::Regular);
    EXPECT_TRUE(a->last.closeAndCheck(*p));
    EXPECT_EQ(a->faults.count(FaultKind::AwakeLimit), 0);
}

// The ceiling of Service passes with a motion in its port: the forced sleep
// is not cancelled by an event (it comes before the ports in a pass), and the
// machine never sees the motion in this life. The update's own timeout comes
// first in a working machine; here it is lost, which is what the ceiling is
// for.
TEST(LoopStory, ForcedSleepWinsOverAnEventInAPort)
{
    World w;
    auto a = boot(w);
    a->toService();
    a->ts.cancel(TimerType::OtaTimeout);
    a->advance(kMaxAwakeServiceUs / kAsmSec - 1);
    a->expectPosition(State::Service, Movement::Stopped);

    w.clock.now += 2 * kAsmSec;   // past the ceiling, no pass in between
    a->post(Event::motionStarted());
    const std::optional<SleepPlan> p = a->settle();
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->reason(), SleepReason::Forced);
    EXPECT_EQ(p->forcedCause(), ForcedCause::StateDurationLimit);
    EXPECT_FALSE(p->motion()) << "a forced sleep wakes only on its timer and the PMU";
    a->expectPosition(State::Service, Movement::Stopped);
    EXPECT_EQ(a->faults.count(FaultKind::AwakeLimit), 1);
}
