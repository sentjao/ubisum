// The fault report end to end (spec change Ch3 10, 11, 14; A2b-2): a service
// records a fault in the REAL fault record, the flag port rings the REAL loop,
// the REAL machine arms the report on the REAL timer service, and the report
// leaves when its deadline comes in a position with radio. The sending side
// (freeze, encode, ack) is not written yet; the tests play its part by calling
// freezeForReport() and markReported() on the record.
#include "assembly/Assembly.h"
#include "assembly/RigTime.h"
#include "assembly/World.h"
#include "core/StartInfo.h"
#include "core/loop/FaultRecordData.h"
#include "core/loop/TimerTableData.h"
#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

constexpr uint64_t kBatchS = MachineConfig{}.faultReportBatchDelayUs / kAsmSec;

std::unique_ptr<Assembly> boot(World& w, StartInfo info = Assembly::fresh(), Assembly::Options o = {})
{
    return std::make_unique<Assembly>(w, info, o);
}

uint16_t op(OperationKind k)
{
    return static_cast<uint16_t>(k);
}

uint64_t faultReportDeadline(const World& w)
{
    return w.rtc.entries[entryId(TimerType::FaultReport)].deadlineUs;
}

// The sending side took the rows into the report it sent; no ack yet.
void sendingSideTakesTheReport(Assembly& a)
{
    a.recorder.freezeForReport();
}

}  // namespace

// The whole path for an ordinary fault: the device sleeps through the batch
// hour and wakes for the report -- the report's deadline is the wake-up, not
// the HEARTBEAT twelve hours later.
TEST(FaultReport, OrdinaryFaultWakesTheDeviceAfterTheBatchDelay)
{
    World w;
    std::optional<SleepPlan> p;
    {
        auto a = boot(w);
        a->toGuard();
        a->recordFault(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
        p = a->settle();
        ASSERT_TRUE(a->ts.isArmed(TimerType::FaultReport));
        EXPECT_EQ(faultReportDeadline(w), w.clock.now + kBatchS * kAsmSec);
        EXPECT_EQ(a->countOf(MessageType::FaultReport), 0) << "rule 1 only arms";
        ASSERT_TRUE(p.has_value());
        ASSERT_TRUE(p->wakeAtUs().has_value());
        EXPECT_EQ(*p->wakeAtUs(), faultReportDeadline(w));
        ASSERT_TRUE(a->last.closeAndCheck(*p));
    }
    const int sessions = w.outbox.sessions;

    w.clock.now = *p->wakeAtUs();   // asleep until the alarm
    auto b = boot(w, Assembly::deepSleepWake());
    b->settle();
    EXPECT_EQ(b->countOf(MessageType::FaultReport), 1);
    EXPECT_EQ(w.outbox.sessions, sessions + 1);
    ASSERT_TRUE(b->ts.isArmed(TimerType::FaultReport)) << "the minimum interval";
    EXPECT_EQ(faultReportDeadline(w), w.clock.now + MachineConfig{}.faultReportMinIntervalUs);
}

// Ch3 14: the deadline came in a trip, the report goes on the entry into
// Guard -- not at the next HEARTBEAT.
TEST(FaultReport, ExpiresInTripThenSentOnGuardEntry)
{
    World w;
    auto a = boot(w);
    a->toTripMoving();
    a->recordFault(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    a->settle();
    ASSERT_TRUE(a->makeDue(TimerType::FaultReport));   // the hour is over
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::FaultReport), 0) << "no radio in a trip";
    EXPECT_FALSE(a->ts.isArmed(TimerType::FaultReport)) << "postponed: not armed";

    a->post(Event::createMotionStopped());
    a->advance(61);                                    // Autosleep: back to Guard
    a->expectPosition(State::Guard, Movement::Stopped);
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::FaultReport), 1);
}

// Ch3 14: an urgent fault while a report is armed for later: at once.
TEST(FaultReport, DegradingWhileArmedSentAtOnce)
{
    World w;
    auto a = boot(w);
    a->toGuard();
    a->recordFault(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    a->settle();   // armed in 1 h
    a->recordFault(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::FaultReport), 1);
}

// Ch3 14 and 10.6: in Depleted the faults are kept, nothing is sent; after
// the recovery the rows are still there for the HELLO.
TEST(FaultReport, DepletedThenHelloCarriesUnsent)
{
    World w;
    auto a = boot(w);
    a->toGuard();
    a->post(Event::createBatteryReserve());
    a->settle();
    ASSERT_EQ(a->sm.powerMode(), PowerMode::Depleted);

    a->recordFault(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::FaultReport), 0);
    EXPECT_FALSE(a->ts.isArmed(TimerType::FaultReport));
    EXPECT_TRUE(a->recorder.hasOutstandingRows());

    const int hello0 = a->countOf(MessageType::Hello);
    a->post(Event::createBatteryRecovered());
    a->settle();
    EXPECT_EQ(a->sm.powerMode(), PowerMode::Normal);
    EXPECT_EQ(a->countOf(MessageType::Hello), hello0 + 1);
    EXPECT_FALSE(a->ts.isArmed(TimerType::FaultReport)) << "the rows go along with HELLO";
    EXPECT_TRUE(a->recorder.hasOutstandingRows()) << "still there for the sending side";
}

// Ch3 14, scenario 6 of the A2b discussion.
TEST(FaultReport, SentUnackedDegradingRowDoesNotMakeOrdinaryFaultUrgent)
{
    World w;
    auto a = boot(w);
    a->toGuard();
    a->recordFault(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));
    a->settle();
    ASSERT_EQ(a->countOf(MessageType::FaultReport), 1);
    sendingSideTakesTheReport(*a);   // the ack is lost
    const uint64_t next = faultReportDeadline(w);

    a->advance(60);
    a->recordFault(FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::FaultReport), 1);
    EXPECT_EQ(faultReportDeadline(w), next) << "not moved to now";
}

TEST(FaultReport, NewDegradingOccurrenceWhilePreviousRowAwaitsAckIsUrgent)
{
    World w;
    auto a = boot(w);
    a->toGuard();
    a->recordFault(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));
    a->settle();
    sendingSideTakesTheReport(*a);
    a->advance(60);
    a->recordFault(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::FaultReport), 2);
}

// The series ends: the rows were acknowledged before the next deadline, and
// the deadline sends nothing and arms nothing.
TEST(FaultReport, AcknowledgedRowsEndTheSeries)
{
    World w;
    auto a = boot(w);
    a->toGuard();
    a->recordFault(FaultKind::ServiceDegraded, op(OperationKind::MotionRead));
    a->settle();
    const FaultReportSnapshot s = a->recorder.freezeForReport();
    std::vector<uint32_t> ids;
    for (uint8_t i = 0; i < s.rowCount; ++i)
    {
        ids.push_back(s.rows[i].faultId);
    }
    a->recorder.markReported(s.recordId, ids);
    ASSERT_FALSE(a->recorder.hasOutstandingRows());

    ASSERT_TRUE(a->makeDue(TimerType::FaultReport));
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::FaultReport), 1);
    EXPECT_FALSE(a->ts.isArmed(TimerType::FaultReport));
}

// The fault record survives a reset (RTC-no-init): after a watchdog reset the
// rows are still there, the restore arms nothing, the HELLO takes them.
TEST(FaultReport, RowsSurviveAResetAndGoWithHello)
{
    World w;
    {
        auto a = boot(w);
        a->toGuard();
        a->recordFault(FaultKind::OperationTimeout, op(OperationKind::CellScan));
        a->settle();
    }
    w.loseRtc();
    auto b = boot(w, Assembly::resetInfo(ResetReason::Watchdog));
    b->settle();
    b->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_TRUE(b->recorder.hasOutstandingRows());
    EXPECT_FALSE(b->ts.isArmed(TimerType::FaultReport));
    EXPECT_GE(b->countOf(MessageType::Hello), 2);
}

// A power loss wipes the record; the next life has a new recordId.
TEST(FaultReport, PowerLossStartsANewRecordLife)
{
    World w;
    uint32_t firstLife = 0;
    {
        auto a = boot(w);
        a->toGuard();
        firstLife = w.faultRecord.recordId;
        a->recordFault(FaultKind::OperationTimeout, op(OperationKind::CellScan));
        a->settle();
    }
    w.losePower();
    auto b = boot(w, Assembly::resetInfo(ResetReason::PowerOn));
    EXPECT_NE(w.faultRecord.recordId, firstLife);
    EXPECT_FALSE(b->recorder.hasOutstandingRows());
}

// A fault the loop records (here through the same sink the registry, the
// timer service and the loop use) reaches the real record and the machine,
// as on the board (A2b review, M5).
TEST(FaultReport, LoopFaultReachesTheRecordAndArmsTheReport)
{
    World w;
    auto a = boot(w);
    a->toGuard();
    a->faults.record(FaultKind::StaleTimerEntry, 3);
    a->settle();
    EXPECT_TRUE(a->recorder.hasOutstandingRows());
    EXPECT_TRUE(a->ts.isArmed(TimerType::FaultReport));
}

// A2b review, R5-1: a new device lies in Setup on the charger (no limits,
// decision G5); taken off it, it sleeps the ordinary way -- no false
// AwakeLimit, no forced sleep, nothing in the fault record.
TEST(FaultReport, SetupOffTheChargerSleepsWithoutAFault)
{
    World w;
    Assembly::Options o;
    o.externalPower = true;
    auto a = boot(w, Assembly::fresh(), o);
    EXPECT_FALSE(a->advance(5 * 60).has_value()) << "Setup on the charger stays awake";

    a->external.external = false;
    a->post(Event::createExternalPowerDisconnected());
    const std::optional<SleepPlan> p = a->settle();
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(p->reason(), SleepReason::Regular);
    EXPECT_EQ(a->faults.count(FaultKind::AwakeLimit), 0);
    EXPECT_FALSE(a->recorder.hasOutstandingRows());
    EXPECT_EQ(a->radio.forceOffCount, 0);
}

// A2b review, R6-1, through the loop: the table is full of rows sent without
// an ack; a service gives up -- one urgent report, which names it; ordinary
// faults after it start no further urgent sessions.
TEST(FaultReport, UrgentOverflowIsReportedOnceAndNamed)
{
    World w;
    auto a = boot(w);
    a->toGuard();
    for (uint16_t d = 0; d < kFaultRowCount; ++d)
    {
        a->recordFault(FaultKind::StaleTimerEntry, d);
    }
    a->recordFault(FaultKind::OperationTimeout, op(OperationKind::GnssFix));   // overflow
    a->settle();
    a->recorder.freezeForReport();                                              // sent, ack lost

    a->recordFault(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    a->settle();
    ASSERT_EQ(a->countOf(MessageType::FaultReport), 1);
    const FaultReportSnapshot urgent = a->recorder.freezeForReport();           // the sending side
    EXPECT_EQ(urgent.degradedMask, 1u << op(OperationKind::PmuRead));

    for (int i = 0; i < 3; ++i)
    {
        a->advance(60);
        a->recordFault(FaultKind::OperationTimeout, op(OperationKind::CellScan));
        a->settle();
    }
    EXPECT_EQ(a->countOf(MessageType::FaultReport), 1) << "a storm of urgent sessions";
}

// --- A fault lost in sleep ----------------------------------------------------

namespace {

// Guard decides to sleep and the gate closes; then a service records a fault
// in the last milliseconds. The fault port's flag lives in RAM and dies with
// the sleep; the record lives on in RTC memory.
void faultRecordedBetweenThePlanAndTheSleep(World& w, FaultKind kind, uint16_t detail)
{
    auto a = boot(w);
    a->toGuard();
    const std::optional<SleepPlan> p = a->settle();
    ASSERT_TRUE(p.has_value());
    ASSERT_TRUE(a->last.closeAndCheck(*p));
    a->recordFault(kind, detail);
    ASSERT_FALSE(a->ts.isArmed(TimerType::FaultReport)) << "the machine never saw it";
}

}  // namespace

// The deep-sleep wake announces the urgent fault again: the report goes in
// this very wake, not hours later with the next session.
TEST(FaultReport, UrgentFaultLostInSleepIsReportedOnWake)
{
    World w;
    faultRecordedBetweenThePlanAndTheSleep(w, FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    ASSERT_FALSE(HasFatalFailure());
    w.clock.now += 3600 * kAsmSec;
    auto b = boot(w, Assembly::deepSleepWake());
    b->settle();
    EXPECT_EQ(b->countOf(MessageType::FaultReport), 1);
}

// An ordinary fault is not announced: it waits for the next session.
TEST(FaultReport, OrdinaryFaultLostInSleepWaitsForTheNextSession)
{
    World w;
    faultRecordedBetweenThePlanAndTheSleep(w, FaultKind::OperationTimeout, op(OperationKind::GnssFix));
    ASSERT_FALSE(HasFatalFailure());
    w.clock.now += 3600 * kAsmSec;
    auto b = boot(w, Assembly::deepSleepWake());
    b->settle();
    EXPECT_EQ(b->countOf(MessageType::FaultReport), 0);
    EXPECT_FALSE(b->ts.isArmed(TimerType::FaultReport));
    EXPECT_TRUE(b->recorder.hasOutstandingRows()) << "the row is kept for the next session";
}

// After a reset the rows go with HELLO: nothing is announced, no report.
TEST(FaultReport, ResetDoesNotAnnounce)
{
    World w;
    faultRecordedBetweenThePlanAndTheSleep(w, FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    ASSERT_FALSE(HasFatalFailure());
    w.loseRtc();
    const int hellos = w.outbox.countOf(MessageType::Hello);
    auto b = boot(w, Assembly::resetInfo());
    b->settle();
    EXPECT_EQ(w.outbox.countOf(MessageType::Hello), hellos + 1);
    EXPECT_EQ(b->countOf(MessageType::FaultReport), 0);
    EXPECT_FALSE(b->ts.isArmed(TimerType::FaultReport));
}
