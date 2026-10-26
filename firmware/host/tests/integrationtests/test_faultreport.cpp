// The fault report end to end (spec change Ch3 10, 11, 14; A2b-2): a service
// records a fault in the REAL fault record, the flag port rings the REAL loop,
// the REAL machine arms the report on the REAL timer service, and the report
// leaves when its deadline comes in a position with radio. The sending side
// (freeze, encode, ack) is not written yet; the tests play its part by calling
// freezeForReport() and markReported() on the record.
#include "AssemblyRig.h"
#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <vector>

using namespace ubisum;

namespace {

constexpr uint64_t kBatchS = MachineConfig{}.faultReportBatchDelayUs / kAsmSec;

std::unique_ptr<Assembly> boot(World& w, StartInfo info = Assembly::fresh())
{
    return std::make_unique<Assembly>(w, info, Assembly::Options{});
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

    a->post(Event::motionStopped());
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
    a->post(Event::batteryReserve());
    a->settle();
    ASSERT_EQ(a->sm.powerMode(), PowerMode::Depleted);

    a->recordFault(FaultKind::ServiceDegraded, op(OperationKind::PmuRead));
    a->settle();
    EXPECT_EQ(a->countOf(MessageType::FaultReport), 0);
    EXPECT_FALSE(a->ts.isArmed(TimerType::FaultReport));
    EXPECT_TRUE(a->recorder.hasOutstandingRows());

    const int hello0 = a->countOf(MessageType::Hello);
    a->post(Event::batteryRecovered());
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
