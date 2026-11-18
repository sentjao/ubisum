// The business processes of the state machine -- what the owner, the thief
// and the cloud see -- each through the whole core: the real machine inside
// the real event loop, with the real ports, timer service, fault record and
// sleep planners. Only the hardware and the services behind the machine are
// faked, and time is virtual. A process is a story over time -- a trip, a
// stop, a sleep, a wake-up -- so these tests see what the machine and the
// loop do together, which the unit tests of each part cannot.
#include "assembly/Assembly.h"
#include "assembly/RigTime.h"
#include "assembly/World.h"
#include "core/StartInfo.h"
#include "core/loop/TimerTableData.h"
#include "services/FakeCommPolicy.h"
#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

// One device over its lives: the World survives, each boot is a new Assembly.
struct Device {
    World w;
    std::unique_ptr<Assembly> a;
    Assembly::Options options;

    void boot(StartInfo info) {
        a.reset();
        a = std::make_unique<Assembly>(w, info, options);
    }

    // The loop plans a sleep; the last check before it lets it happen.
    SleepPlan planSleep() {
        std::optional<SleepPlan> p = a->settle();
        EXPECT_TRUE(p.has_value()) << "the loop did not plan a sleep";
        if (!p)
            return SleepPlan::regular(std::nullopt, false, 0);
        EXPECT_TRUE(a->last.closeAndCheck(*p)) << "the last check cancelled the sleep";
        return *p;
    }

    // Deep sleep until `atUs`, then a new life on the same RTC memory.
    void sleepUntil(uint64_t atUs) {
        a.reset();
        if (atUs > w.clock.now)
        {
            w.clock.now = atUs;
        }
        boot(Assembly::deepSleepWake());
    }

    // Deep sleep until the timer the plan wakes for.
    void sleepUntilTheAlarm(const SleepPlan& p) {
        ASSERT_TRUE(p.wakeAtUs().has_value()) << "no alarm to wake for";
        sleepUntil(*p.wakeAtUs());
    }

    // A reset: RTC memory is lost, NVS and the fault record survive.
    void reset(ResetReason reason) {
        a.reset();
        w.loseRtc();
        boot(Assembly::resetInfo(reason));
    }

    bool sawCall(const std::string& prefix) const { return w.journal.has(prefix); }
};

constexpr uint64_t kMinute = 60 * kAsmSec;
constexpr uint64_t kHour = 60 * kMinute;

uint64_t heartbeatDeadline(const World& w) {
    return w.rtc.entries[entryId(TimerType::Heartbeat)].deadlineUs;
}

uint16_t op(OperationKind k) {
    return static_cast<uint16_t>(k);
}

}  // namespace

// Guard sleeps deeply; the HEARTBEAT deadline wakes it, the HEARTBEAT
// leaves, and the device sleeps again until the next one.
TEST(Process, GuardWakesForHeartbeatAndSleepsAgain)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toGuard();
    const SleepPlan first = d.planSleep();
    ASSERT_TRUE(first.wakeAtUs().has_value());
    EXPECT_EQ(*first.wakeAtUs(), heartbeatDeadline(d.w)) << "Guard wakes for its HEARTBEAT";
    EXPECT_TRUE(first.motion()) << "Guard wakes on motion too";
    const int beats = d.w.outbox.countOf(MessageType::Heartbeat);

    d.sleepUntilTheAlarm(first);
    const SleepPlan second = d.planSleep();
    EXPECT_EQ(d.w.outbox.countOf(MessageType::Heartbeat), beats + 1);
    ASSERT_TRUE(second.wakeAtUs().has_value());
    EXPECT_EQ(*second.wakeAtUs(), d.w.clock.now + FakeCommPolicy::kHeartbeatUs)
        << "the next one a full interval from handling";
    d.a->expectPosition(State::Guard, Movement::Stopped);
}

// Guard asleep; the owner starts riding with the token. Check finds the
// key within a fraction of a second, Trip on the move, no session.
TEST(Process, OwnerRidesOffWithToken)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toGuard();
    d.sleepUntil(d.w.clock.now + kHour);   // woken by the motion sensor

    const int sessions = d.w.outbox.sessions;
    d.a->post(Event::createMotionStarted());
    d.a->settle();
    d.a->expectPosition(State::Check, Movement::Moving);
    EXPECT_NE(d.a->auth.order(), 0u) << "a key search was ordered";
    EXPECT_TRUE(d.a->ts.isArmed(TimerType::CheckLimit));

    d.a->auth.answerFound(KeyKind::Token);
    d.a->settle();
    d.a->expectPosition(State::Trip, Movement::Moving);
    EXPECT_TRUE(d.a->sm.reasons().has(StateReason::Token));
    EXPECT_TRUE(d.a->ts.isArmed(TimerType::TripRecheck));
    EXPECT_FALSE(d.a->ts.isArmed(TimerType::CheckLimit));
    EXPECT_EQ(d.w.outbox.sessions, sessions) << "no radio in Check and Trip";
    EXPECT_EQ(d.a->count(Counter::ChecksByToken), 1u);
}

// A traffic light. The stop starts the end-of-trip countdown; moving
// off before it ends is a new check, not the end of the trip.
TEST(Process, TrafficLightIsANewCheck)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toTripMoving();

    d.a->post(Event::createMotionStopped());
    d.a->settle();
    d.a->expectPosition(State::Trip, Movement::Stopped);
    EXPECT_TRUE(d.a->ts.isArmed(TimerType::Autosleep));
    EXPECT_FALSE(d.a->ts.isArmed(TimerType::TripRecheck));

    d.a->advance(40);
    d.a->expectPosition(State::Trip, Movement::Stopped);
    d.a->post(Event::createMotionStarted());
    d.a->settle();
    d.a->expectPosition(State::Check, Movement::Moving);
    EXPECT_FALSE(d.a->ts.isArmed(TimerType::Autosleep)) << "the exit from Trip cancels it";

    d.a->advance(25);   // past the moment Autosleep would have come due
    d.a->expectPosition(State::Check, Movement::Moving);
    d.a->auth.answerFound();
    d.a->settle();
    d.a->expectPosition(State::Trip, Movement::Moving);
    EXPECT_EQ(d.a->count(Counter::ChecksTotal), 2u);
}

// A thief rides off without a key. The incident starts when the key
// check gives up, with the movement already confirmed; the stop takes one
// position point and starts the ladder.
TEST(Process, ThiefRidesOffWithoutKey)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toCheckMoving();
    const int sessions = d.w.outbox.sessions;

    d.a->advance(d.a->config.config.keyCheckLimitUs / kAsmSec);
    d.a->expectPosition(State::Incident, Movement::Moving);
    EXPECT_TRUE(d.a->sm.reasons().has(StateReason::NoKey));
    const OutboxItem* start = d.w.outbox.last(MessageType::IncidentStart);
    ASSERT_NE(start, nullptr);
    EXPECT_TRUE(start->movementConfirmed) << "30 s of movement is past consistentMovementS";
    EXPECT_GT(d.w.outbox.sessions, sessions) << "the alarm leaves at once";
    EXPECT_TRUE(d.a->ts.isArmed(TimerType::Gnss));
    EXPECT_TRUE(d.a->ts.isArmed(TimerType::IncidentTx));

    d.w.journal.clear();
    d.a->post(Event::createMotionStopped());
    d.a->settle();
    d.a->expectPosition(State::Incident, Movement::Stopped);
    EXPECT_FALSE(d.a->ts.isArmed(TimerType::Gnss)) << "a stopped bike does not move";
    EXPECT_TRUE(d.a->ts.isArmed(TimerType::Still));
    EXPECT_TRUE(d.w.journal.inOrder({"requestTrackPoint()", "requestSession()"})) << d.w.journal.dump();

    d.a->advance(61);
    d.a->expectPosition(State::Incident, Movement::Stopped1Min);
}

// Someone moved the bike a metre. The check gives up while it stands:
// a short movement -- INCIDENT_START and INCIDENT_CLOSED in one go, back to
// Guard, the cloud does not alarm.
TEST(Process, BikeMovedAMetreIsAShortIncident)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toCheckMoving();
    d.a->advance(8);
    d.a->post(Event::createMotionStopped());
    d.a->settle();
    d.a->expectPosition(State::Check, Movement::Stopped);

    d.a->advance(30);
    d.a->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_TRUE(d.a->sm.reasons().has(StateReason::ShortMovement));
    const OutboxItem* closed = d.w.outbox.last(MessageType::IncidentClosed);
    ASSERT_NE(closed, nullptr);
    EXPECT_EQ(closed->closeReason, StateReason::ShortMovement);
    EXPECT_EQ(closed->movementDurationMs, 8000u) << "waiting for the key does not count";
    EXPECT_EQ(d.w.outbox.countOf(MessageType::IncidentStart), 1);
    EXPECT_EQ(d.a->count(Counter::ShortIncidents), 1u);
}

// A tamper on the parked bike, then the owner reports it stolen. One
// incident with both reasons; a key no longer closes it.
TEST(Process, TamperThenStolenIsOneIncident)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toGuard();
    d.a->post(Event::createTamperA());
    d.a->settle();
    d.a->expectPosition(State::Incident, Movement::Stopped);
    const IncidentId id = d.a->sm.fields().incidentId;
    EXPECT_EQ(d.w.outbox.countOf(MessageType::Tamper), 1);
    EXPECT_EQ(d.w.outbox.countOf(MessageType::IncidentStart), 1);

    d.w.journal.clear();
    const CmdSeq seq = d.a->command(EventType::CmdStolen);
    d.a->settle();
    EXPECT_TRUE(d.a->sm.reasons().has(StateReason::TamperA));
    EXPECT_TRUE(d.a->sm.reasons().has(StateReason::Stolen));
    EXPECT_EQ(d.a->sm.fields().incidentId, id) << "no second incident";
    EXPECT_TRUE(d.sawCall("ack(" + std::to_string(seq) + ")"));
    EXPECT_EQ(d.a->sm.lastCmdSeq(), seq);
    EXPECT_TRUE(d.w.journal.inOrder({"persist(Incident", "ack("})) << d.w.journal.dump();

    d.w.journal.clear();
    d.a->post(Event::createMotionStarted());
    d.a->settle();
    d.a->expectPosition(State::Incident, Movement::Moving);
    EXPECT_FALSE(d.sawCall("requestCheck(")) << "after STOLEN no key is searched";
}

// A command reaches the machine; in Depleted the command processor's gate
// stops it before the machine: L does not move, and the cloud repeats it
// later.
TEST(Process, CommandIsAcceptedExceptInDepleted)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toGuard();
    const CmdSeq seq = d.a->command(EventType::CmdCloseIncident);
    d.a->settle();
    EXPECT_TRUE(d.sawCall("ack(" + std::to_string(seq) + ")"));
    EXPECT_EQ(d.a->sm.lastCmdSeq(), seq);

    d.a->post(Event::createBatteryReserve());
    d.a->settle();
    ASSERT_EQ(d.a->sm.powerMode(), PowerMode::Depleted);
    d.w.journal.clear();
    d.a->command(EventType::CmdCloseIncident);
    d.a->settle();
    EXPECT_EQ(d.a->sm.lastCmdSeq(), seq) << "not taken: the cloud repeats it";
    EXPECT_FALSE(d.sawCall("ack(")) << d.w.journal.dump();
    // Counted at the gate; the machine never saw it, so no broken contract.
    EXPECT_EQ(d.a->count(Counter::CommandsInDepleted), 1u);
    EXPECT_EQ(d.a->faults.countContract(ContractViolationKind::CommandInDepleted), 0);
}

// The token fell out on the ride and the owner picked it up. The next
// start searches for a key; the key closes the incident and opens a trip.
TEST(Process, KeyClosesTheIncidentOnTheNextStart)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toIncidentStopped1Min();
    const IncidentId id = d.a->sm.fields().incidentId;

    d.w.journal.clear();
    d.a->post(Event::createMotionStarted());
    d.a->settle();
    d.a->expectPosition(State::Incident, Movement::Moving);
    EXPECT_TRUE(d.sawCall("requestCheck(")) << "a start in an incident searches for the key";

    const int sessions = d.w.outbox.sessions;
    d.a->auth.answerFound(KeyKind::Token, 7);
    d.a->settle();
    d.a->expectPosition(State::Trip, Movement::Moving);
    const OutboxItem* closed = d.w.outbox.last(MessageType::IncidentClosed);
    ASSERT_NE(closed, nullptr);
    EXPECT_EQ(closed->incidentId, id);
    EXPECT_EQ(closed->closeReason, StateReason::Token);
    EXPECT_EQ(closed->keyId, 7u);
    EXPECT_GT(d.w.outbox.sessions, sessions) << "INCIDENT_CLOSED leaves at once, even in Trip";
    EXPECT_EQ(d.a->count(Counter::IncidentsClosedByKey), 1u);
}

// A friend rides off without a key; the owner closes the incident from
// the app. Check looks for the key again; there is none: a new incident.
TEST(Process, OwnerClosesOnTheMoveAndANewIncidentFollows)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toIncidentMoving();
    const IncidentId first = d.a->sm.fields().incidentId;

    const CmdSeq seq = d.a->command(EventType::CmdCloseIncident);
    d.a->settle();
    d.a->expectPosition(State::Check, Movement::Moving);
    EXPECT_TRUE(d.a->sm.reasons().has(StateReason::ClosedByOwner));
    const OutboxItem* closed = d.w.outbox.last(MessageType::IncidentClosed);
    ASSERT_NE(closed, nullptr);
    EXPECT_EQ(closed->closeReason, StateReason::ClosedByOwner);
    EXPECT_TRUE(d.sawCall("ack(" + std::to_string(seq) + ")"));

    d.a->advance(d.a->config.config.keyCheckLimitUs / kAsmSec);
    d.a->expectPosition(State::Incident, Movement::Moving);
    EXPECT_NE(d.a->sm.fields().incidentId, first) << "a new incident, a new number";
    EXPECT_EQ(d.w.outbox.countOf(MessageType::IncidentStart), 2);
}

// The battery dies during a stolen-bike incident and is charged later.
// The incident survives whole; the same number, the same reasons; no key search.
TEST(Process, IncidentSurvivesDepletedAndRecovery)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toIncidentStopped1Min();
    d.a->command(EventType::CmdStolen);
    d.a->settle();
    const IncidentId id = d.a->sm.fields().incidentId;

    d.a->post(Event::createBatteryReserve());
    const SleepPlan p = d.planSleep();
    ASSERT_EQ(d.a->sm.powerMode(), PowerMode::Depleted);
    EXPECT_EQ(d.w.outbox.countOf(MessageType::BatteryDead), 1);
    for (size_t i = 0; i < kTimerTypeCount; ++i)
    {
        EXPECT_FALSE(d.a->ts.isArmed(static_cast<TimerType>(i))) << timerName(static_cast<TimerType>(i));
    }
    EXPECT_FALSE(p.wakeAtUs().has_value()) << "only the PMU wakes a depleted device";
    EXPECT_FALSE(p.motion());

    d.sleepUntil(d.w.clock.now + 3 * 24 * kHour);   // the PMU: charged again
    const int starts = d.w.outbox.countOf(MessageType::IncidentStart);
    d.a->post(Event::createBatteryRecovered());
    d.a->settle();
    EXPECT_EQ(d.a->sm.powerMode(), PowerMode::Normal);
    d.a->expectPosition(State::Incident, Movement::Stopped1Min);
    EXPECT_EQ(d.a->sm.fields().incidentId, id);
    EXPECT_TRUE(d.a->sm.reasons().has(StateReason::NoKey));
    EXPECT_TRUE(d.a->sm.reasons().has(StateReason::Stolen));
    EXPECT_EQ(d.w.outbox.countOf(MessageType::IncidentStart), starts + 1) << "repeated, same number";
    const OutboxItem* hello = d.w.outbox.last(MessageType::Hello);
    ASSERT_NE(hello, nullptr);
    EXPECT_EQ(hello->helloReason, HelloReason::Recovered);

    d.w.journal.clear();
    d.a->post(Event::createMotionStarted());
    d.a->settle();
    EXPECT_FALSE(d.sawCall("requestCheck(")) << "STOLEN: a key no longer closes it";
}

// A firmware update: success reboots, failure and silence come back to
// Guard with a report, a movement aborts it.
TEST(Process, UpdateFailsAndReports)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toGuard();
    const CmdSeq seq = d.a->command(EventType::CmdOta);
    d.a->settle();
    d.a->expectPosition(State::Service, Movement::Stopped);
    EXPECT_TRUE(d.sawCall("startUpdate(" + std::to_string(seq) + ")"));
    EXPECT_TRUE(d.a->ts.isArmed(TimerType::OtaTimeout));

    d.a->post(Event::createOtaFinished(OtaOutcome::Error));
    d.a->settle();
    d.a->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_TRUE(d.a->sm.reasons().has(StateReason::OtaFailed));
    const OutboxItem* report = d.w.outbox.last(MessageType::OtaReport);
    ASSERT_NE(report, nullptr);
    EXPECT_EQ(report->ota, OtaOutcome::Error);
}

TEST(Process, UpdateTimesOutAndReports)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toGuard();
    d.a->command(EventType::CmdOta);
    d.a->settle();
    d.a->expectPosition(State::Service, Movement::Stopped);

    d.a->advance(d.a->ota.limitUs / kAsmSec);
    d.a->expectPosition(State::Guard, Movement::Stopped);
    const OutboxItem* report = d.w.outbox.last(MessageType::OtaReport);
    ASSERT_NE(report, nullptr);
    EXPECT_EQ(report->ota, OtaOutcome::Timeout);
    EXPECT_TRUE(d.sawCall("abortUpdate()"));
}

TEST(Process, MovementAbortsTheUpdate)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toGuard();
    d.a->command(EventType::CmdOta);
    d.a->settle();

    d.w.journal.clear();
    d.a->post(Event::createMotionStarted());
    d.a->settle();
    d.a->expectPosition(State::Check, Movement::Moving);
    EXPECT_TRUE(d.w.journal.inOrder({"abortUpdate()", "requestCheck("})) << d.w.journal.dump();
    EXPECT_FALSE(d.a->ts.isArmed(TimerType::OtaTimeout));
}

TEST(Process, UpdateSucceedsAndReboots)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toGuard();
    d.a->command(EventType::CmdOta);
    d.a->settle();

    d.a->post(Event::createOtaFinished(OtaOutcome::Success));
    d.a->settle();
    EXPECT_TRUE(d.sawCall("reboot()"));

    d.reset(ResetReason::OtaReboot);
    d.a->settle();
    d.a->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_TRUE(d.a->sm.reasons().has(StateReason::Boot));
    const OutboxItem* hello = d.w.outbox.last(MessageType::Hello);
    ASSERT_NE(hello, nullptr);
    EXPECT_EQ(hello->helloReason, HelloReason::Reset);
    EXPECT_EQ(hello->resetReason, ResetReason::OtaReboot);
}

// The modem's current peak resets the chip in the middle of a riding
// incident. The incident comes back with its number; HELLO says why; the bike
// still moving starts the movement again at once.
TEST(Process, ResetInTheMiddleOfAnIncident)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toIncidentMoving();
    const IncidentId id = d.a->sm.fields().incidentId;
    const int starts = d.w.outbox.countOf(MessageType::IncidentStart);

    d.reset(ResetReason::Brownout);
    d.a->settle();
    d.a->expectPosition(State::Incident, Movement::Stopped);
    EXPECT_EQ(d.a->sm.fields().incidentId, id);
    EXPECT_EQ(d.w.outbox.countOf(MessageType::IncidentStart), starts + 1) << "repeated, same number";
    const OutboxItem* hello = d.w.outbox.last(MessageType::Hello);
    ASSERT_NE(hello, nullptr);
    EXPECT_EQ(hello->helloReason, HelloReason::Reset);
    EXPECT_EQ(hello->resetReason, ResetReason::Brownout);
    EXPECT_EQ(hello->state, State::Incident);
    EXPECT_FALSE(d.a->ts.isArmed(TimerType::Gnss)) << "after the reset the bike counts as standing";
    EXPECT_EQ(heartbeatDeadline(d.w), d.w.clock.now + FakeCommPolicy::kHeartbeatUs)
        << "HELLO is the telemetry: a full interval";

    d.w.journal.clear();
    d.a->post(Event::createMotionStarted());
    d.a->settle();
    d.a->expectPosition(State::Incident, Movement::Moving);
    EXPECT_TRUE(d.sawCall("requestCheck("));
}

// An ordinary fault in Guard waits for the batch hour; the owner rides
// off, the hour comes in the trip -- postponed; the end of the trip sends it,
// and an acknowledged report ends the series.
TEST(Process, FaultReportWaitsForTheEndOfTheTrip)
{
    Device d;
    d.boot(Assembly::fresh());
    d.a->toGuard();
    d.a->recordFault(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    d.a->settle();
    ASSERT_TRUE(d.a->ts.isArmed(TimerType::FaultReport));
    const uint64_t due = d.w.rtc.entries[entryId(TimerType::FaultReport)].deadlineUs;

    d.a->post(Event::createMotionStarted());
    d.a->settle();
    d.a->auth.answerFound();
    d.a->settle();
    d.a->rideWithTheOwnersKey(due + kMinute);   // a long ride: a key check every few minutes
    ASSERT_FALSE(HasFatalFailure());
    EXPECT_EQ(d.w.outbox.countOf(MessageType::FaultReport), 0) << "no radio in a trip";
    EXPECT_FALSE(d.a->ts.isArmed(TimerType::FaultReport)) << "postponed: not armed";

    d.a->post(Event::createMotionStopped());
    d.a->settle();
    d.a->advance(61);   // Autosleep: back to Guard
    d.a->expectPosition(State::Guard, Movement::Stopped);
    d.a->settle();
    EXPECT_EQ(d.w.outbox.countOf(MessageType::FaultReport), 1);
    ASSERT_TRUE(d.a->ts.isArmed(TimerType::FaultReport)) << "the minimum interval";

    const FaultReportSnapshot s = d.a->recorder.freezeForReport();
    std::vector<uint32_t> ids;
    for (uint8_t i = 0; i < s.rowCount; ++i)
    {
        ids.push_back(s.rows[i].faultId);
    }
    d.a->recorder.markReported(s.recordId, ids);
    EXPECT_FALSE(d.a->recorder.hasOutstandingRows());
    ASSERT_TRUE(d.a->makeDue(TimerType::FaultReport));
    d.a->settle();
    EXPECT_EQ(d.w.outbox.countOf(MessageType::FaultReport), 1) << "nothing to send: the series ends";
    EXPECT_FALSE(d.a->ts.isArmed(TimerType::FaultReport));
}
