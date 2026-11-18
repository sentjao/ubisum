// The fault report in the machine (spec change Ch3 10.3, 10.6; A2b-2): when a
// report is due. The machine alone, with a fake fault record that answers the
// two questions (FakeFaultBacklog). The same rules through the real loop and
// the real fault record: integrationtests/test_faultreport.cpp.
#include "Rig.h"
#include <gtest/gtest.h>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

constexpr uint64_t kBatchUs = MachineConfig{}.faultReportBatchDelayUs;
constexpr uint64_t kMinIntervalUs = MachineConfig{}.faultReportMinIntervalUs;

void ordinaryFault(Rig& r)
{
    r.faults.outstanding = true;
    r.handle(Event::createFaultRecorded());
}

void degradingFault(Rig& r)
{
    r.faults.outstanding = true;
    r.faults.newDegrading = true;
    r.handle(Event::createFaultRecorded());
}

// The sending side took the rows into a report: nothing new is urgent.
void reportTaken(Rig& r)
{
    r.faults.newDegrading = false;
}

}  // namespace

// --- Rule 1: FaultRecorded arms ----------------------------------------------

TEST(FaultReportCells, OrdinaryFaultWaitsForTheBatch)
{
    Rig r;
    r.toGuard();
    ordinaryFault(r);
    ASSERT_TRUE(r.timers.armed(TimerType::FaultReport));
    EXPECT_EQ(r.timers.deadline(TimerType::FaultReport), r.clock.now + kBatchUs);
    EXPECT_EQ(r.outbox.countOf(MessageType::FaultReport), 0) << "rule 1 only arms";
}

TEST(FaultReportCells, OrdinaryFaultLeavesAnArmedReportAlone)
{
    Rig r;
    r.toGuard();
    ordinaryFault(r);
    const uint64_t due = r.timers.deadline(TimerType::FaultReport);
    r.advance(600);
    ordinaryFault(r);
    EXPECT_EQ(r.timers.deadline(TimerType::FaultReport), due) << "the batch is not pushed back";
}

TEST(FaultReportCells, DegradingFaultMovesAnArmedReportToNow)
{
    Rig r;
    r.toGuard();
    ordinaryFault(r);   // due in 1 h
    r.advance(60);
    degradingFault(r);
    ASSERT_TRUE(r.timers.armed(TimerType::FaultReport));
    EXPECT_EQ(r.timers.deadline(TimerType::FaultReport), r.clock.now);
}

TEST(FaultReportCells, FaultIsHandledNotIgnored)
{
    Rig r;
    r.toCheckMoving();
    const uint32_t ignored0 = r.count(Counter::IgnoredEvents);
    ordinaryFault(r);
    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0);
    EXPECT_TRUE(r.timers.armed(TimerType::FaultReport)) << "armed in Check too; the deadline decides";
}

// --- Rule 2: Timer(FaultReport) sends where there is radio --------------------

TEST(FaultReportCells, ReportInGuardSendsAndWaitsTheMinimumInterval)
{
    Rig r;
    r.toGuard();
    ordinaryFault(r);
    const int sessions0 = r.outbox.sessions;
    r.fire(TimerType::FaultReport);
    EXPECT_EQ(r.outbox.countOf(MessageType::FaultReport), 1);
    EXPECT_EQ(r.outbox.sessions, sessions0 + 1);
    ASSERT_TRUE(r.timers.armed(TimerType::FaultReport));
    EXPECT_EQ(r.timers.deadline(TimerType::FaultReport), r.clock.now + kMinIntervalUs);
    const OutboxItem* item = r.outbox.last(MessageType::FaultReport);
    ASSERT_NE(item, nullptr);
    EXPECT_EQ(item->state, State::Guard) << "the position at handling";
}

// Every incident column has radio: the bike may never come back to Guard.
TEST(FaultReportCells, ReportInEveryIncidentColumnSends)
{
    struct Case {
        const char* name;
        void (Rig::*reach)();
    };
    const Case cases[] = {
        {"Incident/Moving", &Rig::toIncidentMoving},
        {"Incident/Stopped", &Rig::toIncidentStopped},
        {"Incident/Stopped1Min", &Rig::toIncidentStopped1Min},
    };
    for (const Case& c : cases)
    {
        SCOPED_TRACE(c.name);
        Rig r;
        (r.*c.reach)();
        ordinaryFault(r);
        r.fire(TimerType::FaultReport);
        EXPECT_EQ(r.outbox.countOf(MessageType::FaultReport), 1);
        const OutboxItem* item = r.outbox.last(MessageType::FaultReport);
        ASSERT_NE(item, nullptr);
        EXPECT_EQ(item->incidentId, r.sm.fields().incidentId);
    }
}

TEST(FaultReportCells, NothingToSendEndsTheSeries)
{
    Rig r;
    r.toGuard();
    ordinaryFault(r);
    r.faults.outstanding = false;   // the rows went along with a HEARTBEAT and were acknowledged
    const int sessions0 = r.outbox.sessions;
    r.fire(TimerType::FaultReport);
    EXPECT_EQ(r.outbox.countOf(MessageType::FaultReport), 0);
    EXPECT_EQ(r.outbox.sessions, sessions0);
    EXPECT_FALSE(r.timers.armed(TimerType::FaultReport)) << "not re-armed: the series is over";
}

// Check, Trip and Service have no radio: the report is postponed -- consumed
// and not re-armed. Handled, not ignored; no session.
TEST(FaultReportCells, ReportWithoutRadioIsPostponed)
{
    struct Case {
        const char* name;
        void (Rig::*reach)();
    };
    const Case cases[] = {
        {"Check/Moving", &Rig::toCheckMoving},
        {"Trip/Moving", &Rig::toTripMoving},
        {"Trip/Stopped", &Rig::toTripStopped},
        {"Service", &Rig::toService},
    };
    for (const Case& c : cases)
    {
        SCOPED_TRACE(c.name);
        Rig r;
        (r.*c.reach)();
        ordinaryFault(r);
        const int sessions0 = r.outbox.sessions;
        const uint32_t ignored0 = r.count(Counter::IgnoredEvents);
        r.fire(TimerType::FaultReport);
        EXPECT_EQ(r.outbox.countOf(MessageType::FaultReport), 0);
        EXPECT_EQ(r.outbox.sessions, sessions0);
        EXPECT_FALSE(r.timers.armed(TimerType::FaultReport));
        EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0);
    }
}

// --- Rule 3: the entry into Guard or Incident takes a postponed report --------

// Scenario 5 of the A2b discussion: due during a trip, sent on the way back
// into Guard -- not at the next HEARTBEAT.
TEST(FaultReportCells, PostponedInTripArmedForNowOnGuardEntry)
{
    Rig r;
    r.toTripStopped();
    ordinaryFault(r);
    r.fire(TimerType::FaultReport);   // postponed
    ASSERT_FALSE(r.timers.armed(TimerType::FaultReport));

    r.fire(TimerType::Autosleep);     // the trip is over
    r.expectPosition(State::Guard, Movement::Stopped);
    ASSERT_TRUE(r.timers.armed(TimerType::FaultReport));
    EXPECT_EQ(r.timers.deadline(TimerType::FaultReport), r.clock.now);

    r.fire(TimerType::FaultReport);
    EXPECT_EQ(r.outbox.countOf(MessageType::FaultReport), 1);
}

TEST(FaultReportCells, PostponedInCheckArmedForNowOnIncidentEntry)
{
    Rig r;
    r.toCheckMoving();
    ordinaryFault(r);
    r.fire(TimerType::FaultReport);   // postponed
    r.fire(TimerType::CheckLimit);    // no key: an incident
    ASSERT_EQ(r.sm.state(), State::Incident);
    ASSERT_TRUE(r.timers.armed(TimerType::FaultReport));
    EXPECT_EQ(r.timers.deadline(TimerType::FaultReport), r.clock.now);
}

// Only Guard and Incident take a postponed report: entering another state
// without radio leaves it postponed (not armed for a deadline that would only
// postpone it again).
TEST(FaultReportCells, EntryIntoCheckLeavesAPostponedReportPostponed)
{
    Rig r;
    r.toTripStopped();
    ordinaryFault(r);
    r.fire(TimerType::FaultReport);   // postponed
    r.motionStarted();                // Trip/Stopped -> Check
    ASSERT_EQ(r.sm.state(), State::Check);
    EXPECT_FALSE(r.timers.armed(TimerType::FaultReport));
}

TEST(FaultReportCells, EntryWithoutRowsArmsNothing)
{
    Rig r;
    r.toTripStopped();
    r.fire(TimerType::Autosleep);
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_FALSE(r.timers.armed(TimerType::FaultReport));
}

TEST(FaultReportCells, EntryKeepsAnArmedReportsDeadline)
{
    Rig r;
    r.toCheckMoving();
    ordinaryFault(r);                  // due in 1 h, not yet due
    const uint64_t due = r.timers.deadline(TimerType::FaultReport);
    r.keyFound();                      // Trip
    r.motionStopped();
    r.fire(TimerType::Autosleep);      // Guard
    EXPECT_EQ(r.timers.deadline(TimerType::FaultReport), due) << "armed: the batch keeps its time";
}

// --- Rule 4 and Ch3 10.6: Setup, restore, Depleted -----------------------------

TEST(FaultReportCells, SetupKeepsTheRowsForTheBindingHello)
{
    Rig r;
    r.startFresh();
    const uint32_t ignored0 = r.count(Counter::IgnoredEvents);
    ordinaryFault(r);
    EXPECT_FALSE(r.timers.armed(TimerType::FaultReport)) << "nowhere to send before the binding";
    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0) << "a fault in Setup is not noise";

    r.handle(Event::createBindingComplete());
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.outbox.countOf(MessageType::Hello), 1);
    EXPECT_FALSE(r.timers.armed(TimerType::FaultReport)) << "the rows go along with the binding HELLO";
}

TEST(FaultReportCells, RestoreArmsNothing)
{
    Rig r;
    r.toGuard();
    r.faults.outstanding = true;
    r.reset(ResetReason::Watchdog);
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_GE(r.outbox.countOf(MessageType::Hello), 1);
    EXPECT_FALSE(r.timers.armed(TimerType::FaultReport)) << "the rows go along with HELLO";
}

TEST(FaultReportCells, DepletedCancelsIgnoresAndLeavesTheRowsForHello)
{
    Rig r;
    r.toGuard();
    ordinaryFault(r);
    r.handle(Event::createBatteryReserve());
    ASSERT_EQ(r.sm.powerMode(), PowerMode::Depleted);
    EXPECT_FALSE(r.timers.armed(TimerType::FaultReport)) << "every timer cancelled";

    const uint32_t ignored0 = r.count(Counter::IgnoredEvents);
    degradingFault(r);
    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0 + 1);
    EXPECT_FALSE(r.timers.armed(TimerType::FaultReport)) << "not even urgent: the modem stays off";

    const int hello0 = r.outbox.countOf(MessageType::Hello);
    r.handle(Event::createBatteryRecovered());
    EXPECT_EQ(r.sm.powerMode(), PowerMode::Normal);
    EXPECT_EQ(r.outbox.countOf(MessageType::Hello), hello0 + 1);
    EXPECT_FALSE(r.timers.armed(TimerType::FaultReport)) << "the rows go along with HELLO";
    EXPECT_EQ(r.outbox.countOf(MessageType::FaultReport), 0);
}

// --- Urgency at the machine's level (Ch3 10.4) ---------------------------------

TEST(FaultReportCells, SentUnackedDegradingRowDoesNotMakeOrdinaryFaultUrgent)
{
    Rig r;
    r.toGuard();
    degradingFault(r);
    r.fire(TimerType::FaultReport);
    reportTaken(r);   // frozen, no ack yet: still outstanding, nothing new is urgent
    const uint64_t next = r.timers.deadline(TimerType::FaultReport);
    r.advance(60);
    ordinaryFault(r);
    EXPECT_EQ(r.timers.deadline(TimerType::FaultReport), next) << "not moved to now";
}

TEST(FaultReportCells, NewDegradingOccurrenceWhilePreviousRowAwaitsAckIsUrgent)
{
    Rig r;
    r.toGuard();
    degradingFault(r);
    r.fire(TimerType::FaultReport);
    reportTaken(r);
    r.advance(60);
    degradingFault(r);   // the same service gave up again: a new row
    EXPECT_EQ(r.timers.deadline(TimerType::FaultReport), r.clock.now);
    r.fire(TimerType::FaultReport);
    EXPECT_EQ(r.outbox.countOf(MessageType::FaultReport), 2);
}
