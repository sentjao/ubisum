// Step 2 of part II: HEARTBEAT without the "postponed" flag (table document,
// draft 3, section 9; review 1, items 8-10; review 2, R6).
//
// These tests run the machine on the real TimerService and the real timer port
// (TypeSetPort), not on FakeTimers: the order in which a notice reaches the
// machine -- after which other event, and whether its entry was re-armed or
// cancelled meanwhile -- is exactly what the rules of section 9.1 depend on.

#include "CallJournal.h"
#include "FakeServices.h"
#include "LoopFakes.h"
#include "core/StateMachine.h"
#include "core/loop/TimerService.h"
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <vector>

using namespace ubisum;

namespace {

constexpr uint64_t kSec = 1'000'000ULL;

// FakeServices.h and LoopFakes.h both have a FakeClock and a FakePowerStatus
// (LoopFakes.h, inline namespace loop_fakes): in a file with both, those two
// names are ambiguous, so this file has its own clock and power status.
class TestClock : public IClock {
public:
    uint64_t nowMonotonicUs() const override { return now; }
    uint64_t now = 1'000'000'000ULL;
};

class PowerOk : public IPowerStatus {
public:
    bool canUpdate() const override { return true; }
};

// The comm policy of FakeServices.h with a short HEARTBEAT interval, so that
// it comes due inside one trip without moving the clock by hours.
class ShortHeartbeatPolicy : public ICommPolicy {
public:
    static constexpr uint64_t kHeartbeatUs = 120 * kSec;

    std::optional<uint64_t> gnssDelayUs(const CommContext& c) const override { return base_.gnssDelayUs(c); }
    std::optional<uint64_t> incidentTxDelayUs(const CommContext& c) const override {
        return base_.incidentTxDelayUs(c);
    }
    uint64_t heartbeatIntervalUs(const CommContext&) const override { return kHeartbeatUs; }

private:
    FakeCommPolicy base_;
};

// The power service would own BatteryCheck; the timer service wants an owner
// for every service job before start(). This one never runs a job.
class IdleJobOwner : public TestSource, public IServiceTimerSink {
public:
    IdleJobOwner(const ActivityDeps& deps, ILock& lock) : TestSource(deps, lock) {}
    void onServiceTimerDue(ServiceTimer) override {}
};

// The machine wired to the real timer service and timer port. Other services
// are the usual fakes. Members are constructed in declaration order.
struct LoopRig {
    CallJournal journal;
    TestClock   clock;
    FakeLog     log;

    // The timer service, as in test_timerservice.cpp.
    TimerTableData   data;
    HostLock         lock;
    FakeAlarm        alarm;
    FakePortLock     portLock;
    TypeSetPort      port{portLock};
    FakeWakeSignal   wake;
    FakeFaultSink    faults;
    FakeTaskIdentity tasks;
    TimerService     timers{TimerServiceDeps{data, lock, alarm, port, wake, clock, faults, faults, tasks}};
    ActivityRig      activity;
    HostLock         ownerLock;
    IdleJobOwner     owner{activity.deps, ownerLock};

    FakeSnapshotStore    snapshots{journal};
    FakeRetainedStore    retained;
    FakeOutbox           outbox{journal};
    FakeMotionSensor     sensor{journal};
    FakeAuthorization    auth{journal};
    FakeTamperMonitor    tamper{journal};
    FakePositioning      positioning{journal};
    FakeCommandReply     reply{journal};
    FakeOta              ota{journal};
    FakeConfigStore      config{journal};
    PowerOk              power;
    FakeDiagnostics      diagnostics;
    ShortHeartbeatPolicy policy;

    Services services{clock, log, timers, snapshots, retained, outbox, sensor, auth, tamper,
                      positioning, reply, ota, config, power, diagnostics, policy};
    StateMachine sm{services};

    // Notices delivered, per timer type: how often the machine saw one.
    std::array<int, kTimerTypeCount> notices{};

    LoopRig() {
        timers.bindOwner(ServiceTimer::BatteryCheck, owner, owner);
        owner.start();
        timers.clearOnResetPath();
        timers.start();
    }

    // --- The loop, as far as the timer port goes ---

    // Lays out what has expired and delivers ONE notice from the port, if any.
    // Returns its type.
    std::optional<TimerType> deliverOne() {
        timers.layoutExpired();
        const std::optional<TimerType> t = port.take();
        if (!t)
            return std::nullopt;
        ++notices[timerIndex(*t)];
        sm.handle(Event::timer(*t));
        return t;
    }

    // Delivers notices until the port stays empty, without moving the clock;
    // at most `limit` of them. Returns how many were delivered.
    int drain(int limit = 16) {
        int n = 0;
        while (n < limit && deliverOne())
        {
            ++n;
        }
        return n;
    }

    // Moves the clock and lets the loop take everything that came due.
    void advance(uint64_t seconds) {
        clock.now += seconds * kSec;
        drain();
    }

    // --- Events from other sources ---

    void handle(const Event& e) { sm.handle(e); }
    void motionStarted() { handle(Event::motionStarted()); }
    void motionStopped() { handle(Event::motionStopped()); }
    void keyFound() {
        ASSERT_NE(sm.fields().authOp, 0u) << "no key search";
        handle(Event::movementAllowed(sm.fields().authOp, KeyKind::Token, 7));
    }
    CmdSeq command(EventType type) {
        const CmdSeq seq = sm.lastCmdSeq() + 1;
        handle(Event::command(type, seq));
        return seq;
    }

    // --- Start ---

    void toGuard() {
        sm.start(StartInfo{}, std::nullopt);
        handle(Event::bindingComplete());
    }
    void toTripMoving() {
        toGuard();
        motionStarted();
        keyFound();
    }

    // A reset: the RTC table and the port (RAM) are lost; the snapshot stays.
    void reset() {
        while (port.take())
        {
        }
        data = TimerTableData{};
        timers.clearOnResetPath();
        timers.start();
        StartInfo info;
        info.kind = StartKind::ColdOrReset;
        info.resetReason = ResetReason::Brownout;
        sm.start(info, snapshots.load());
    }

    // --- Checks ---

    int heartbeats() const { return outbox.countOf(MessageType::Heartbeat); }
    int hellos() const { return outbox.countOf(MessageType::Hello); }
    int heartbeatNotices() const { return notices[timerIndex(TimerType::Heartbeat)]; }

    // Message types in the outbox from position `from`, in order.
    std::vector<MessageType> messagesFrom(size_t from) const {
        std::vector<MessageType> v;
        for (size_t i = from; i < outbox.items.size(); ++i)
        {
            v.push_back(outbox.items[i].type);
        }
        return v;
    }

    void expectPosition(State s, Movement m) const {
        EXPECT_EQ(std::string(stateName(sm.state())), stateName(s));
        EXPECT_EQ(std::string(movementName(sm.movement())), movementName(m));
    }
};

// In Trip/Moving, waits until the Heartbeat deadline is consumed there:
// the HEARTBEAT is postponed. TripRecheck (5 min) is later than the 2 min
// interval, so the trip is not interrupted.
void postponeInTrip(LoopRig& r) {
    ASSERT_EQ(r.sm.state(), State::Trip);
    const int before = r.heartbeatNotices();
    r.advance(ShortHeartbeatPolicy::kHeartbeatUs / kSec);
    ASSERT_EQ(r.heartbeatNotices(), before + 1);
    ASSERT_EQ(r.sm.state(), State::Trip);
    ASSERT_FALSE(r.timers.isArmed(TimerType::Heartbeat)) << "postponed means not armed";
}

}  // namespace

// Section 9.1: the entry into Guard arms the postponed HEARTBEAT for now. The
// bike starts again before the notice reaches the machine: the notice is
// consumed in Check and the HEARTBEAT is postponed again; after the next
// return to Guard it goes exactly once.
TEST(Heartbeat, GuardEntryThenMotionBeforeNotice) {
    LoopRig r;
    r.toTripMoving();
    postponeInTrip(r);

    r.motionStopped();
    r.clock.now += 60 * kSec;          // Autosleep is due.
    ASSERT_EQ(r.deliverOne(), TimerType::Autosleep);
    r.expectPosition(State::Guard, Movement::Stopped);
    ASSERT_TRUE(r.timers.isArmed(TimerType::Heartbeat));

    r.timers.layoutExpired();          // The notice is in the port...
    ASSERT_TRUE(r.port.contains(TimerType::Heartbeat));
    r.motionStarted();                 // ...but the motion comes first.
    r.expectPosition(State::Check, Movement::Moving);
    ASSERT_EQ(r.deliverOne(), TimerType::Heartbeat);
    EXPECT_EQ(r.heartbeats(), 0);      // No radio in Check: postponed again.
    EXPECT_FALSE(r.timers.isArmed(TimerType::Heartbeat));

    r.keyFound();
    r.motionStopped();
    r.advance(60);                     // Autosleep, then the HEARTBEAT.
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.heartbeats(), 1);
    r.drain();
    EXPECT_EQ(r.heartbeats(), 1);      // Exactly once.
    EXPECT_EQ(r.faults.count(FaultKind::StaleTimerEntry), 0);
}

// Section 9.1: the entry into Incident arms it for now as well. The owner
// closes the incident before the notice: the HEARTBEAT goes in Guard and
// carries the position at handling, not the one at the deadline.
TEST(Heartbeat, IncidentEntryThenCloseBeforeNotice) {
    LoopRig r;
    r.toTripMoving();
    postponeInTrip(r);
    r.motionStopped();

    const size_t first = r.outbox.items.size();
    r.handle(Event::tamperA());
    r.expectPosition(State::Incident, Movement::Stopped);
    ASSERT_TRUE(r.timers.isArmed(TimerType::Heartbeat));
    r.timers.layoutExpired();
    ASSERT_TRUE(r.port.contains(TimerType::Heartbeat));

    r.command(EventType::CmdCloseIncident);
    r.expectPosition(State::Guard, Movement::Stopped);
    r.drain();                         // The stale IncidentTx notice, and the HEARTBEAT.

    EXPECT_EQ(r.heartbeats(), 1);
    const OutboxItem* hb = r.outbox.last(MessageType::Heartbeat);
    ASSERT_NE(hb, nullptr);
    EXPECT_EQ(hb->state, State::Guard);
    EXPECT_EQ(hb->incidentId, 0u);
    EXPECT_EQ(r.messagesFrom(first),
              (std::vector<MessageType>{MessageType::IncidentStart, MessageType::Tamper,
                                        MessageType::IncidentClosed, MessageType::Heartbeat}));
}

// Section 9.1: a reset or Depleted before the notice. HELLO replaces the
// postponed HEARTBEAT; the next one is a full interval away, none follows the
// HELLO at once.
TEST(Heartbeat, ResetOrDepletedBeforeImmediateNotice) {
    for (const bool depleted : {false, true}) {
        SCOPED_TRACE(depleted ? "Depleted" : "reset");
        LoopRig r;
        r.toTripMoving();
        postponeInTrip(r);
        r.motionStopped();
        r.clock.now += 60 * kSec;
        ASSERT_EQ(r.deliverOne(), TimerType::Autosleep);   // Guard: armed for now.
        r.timers.layoutExpired();
        ASSERT_TRUE(r.port.contains(TimerType::Heartbeat));

        const int hellos = r.hellos();
        if (depleted)
        {
            r.handle(Event::batteryReserve());               // Cancels every timer.
            ASSERT_EQ(r.deliverOne(), TimerType::Heartbeat);  // Stale: consumed nothing.
            EXPECT_EQ(r.heartbeats(), 0);
            r.handle(Event::batteryRecovered());
        }
        else
        {
            r.reset();
        }

        r.expectPosition(State::Guard, Movement::Stopped);
        EXPECT_EQ(r.hellos(), hellos + 1);
        ASSERT_TRUE(r.timers.isArmed(TimerType::Heartbeat));
        EXPECT_EQ(r.timers.nextDeadline(), r.clock.now + ShortHeartbeatPolicy::kHeartbeatUs);
        r.drain();
        EXPECT_EQ(r.heartbeats(), 0) << "a HEARTBEAT right after the HELLO";
    }
}

// A short movement in Check while the HEARTBEAT is postponed: START and CLOSED
// in one plan, then the HEARTBEAT -- after them, with the incident closed.
TEST(Heartbeat, ShortIncidentBatchBeforeDeferredHeartbeat) {
    LoopRig r;
    r.toGuard();
    r.clock.now += ShortHeartbeatPolicy::kHeartbeatUs - 10 * kSec;
    r.motionStarted();                 // Check, 10 s before the deadline.
    r.clock.now += 5 * kSec;
    r.motionStopped();                 // Moved 5 s: a short movement.
    r.advance(5);                      // The deadline in Check: postponed.
    ASSERT_EQ(r.heartbeatNotices(), 1);
    ASSERT_EQ(r.heartbeats(), 0);

    const size_t first = r.outbox.items.size();
    r.advance(30);                     // CheckLimit: short, Guard; then the HEARTBEAT.
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.messagesFrom(first),
              (std::vector<MessageType>{MessageType::IncidentStart, MessageType::IncidentClosed,
                                        MessageType::Heartbeat}));
    const OutboxItem* hb = r.outbox.last(MessageType::Heartbeat);
    ASSERT_NE(hb, nullptr);
    EXPECT_EQ(hb->incidentId, 0u);
    EXPECT_EQ(r.diagnostics[Counter::ShortIncidents], 1u);
}

// Section 9.3, items 1 and 2: in a trip longer than the interval the timer
// fires once and is not re-armed -- no repeated work; the next deadline is a
// full interval from the handling in Guard, not from the old deadline.
TEST(Heartbeat, LongTripDefersOnceAndRearmsFromHandling) {
    LoopRig r;
    r.toTripMoving();
    const uint64_t due = r.clock.now + ShortHeartbeatPolicy::kHeartbeatUs;
    for (int i = 0; i < 4; ++i) {     // 20 minutes: TripRecheck every 5 min.
        r.advance(300);
        r.expectPosition(State::Check, Movement::Moving);
        r.keyFound();
    }
    EXPECT_EQ(r.heartbeatNotices(), 1) << "the timer worked more than once in the trip";
    EXPECT_EQ(r.heartbeats(), 0);
    EXPECT_FALSE(r.timers.isArmed(TimerType::Heartbeat));

    r.motionStopped();
    r.advance(60);                     // Autosleep, then the HEARTBEAT at once.
    r.expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.heartbeats(), 1);
    const uint64_t handled = r.clock.now;
    EXPECT_GT(handled, due);
    r.timers.cancel(TimerType::ParkingFix);  // Only Heartbeat left in the table.
    EXPECT_EQ(r.timers.nextDeadline(), handled + ShortHeartbeatPolicy::kHeartbeatUs);
}

// R6 (review 2): after entering Guard or Incident with a HEARTBEAT owed, a
// bounded drain of the timer port -- the clock does not move to the next
// interval -- yields the HEARTBEAT. If the entry armed a full interval
// instead of 0, the timer would be armed and the debt would hang unnoticed.
TEST(Heartbeat, DeferredObligationDrainsWithoutAdvancingToNextInterval) {
    for (const bool incident : {false, true}) {
        SCOPED_TRACE(incident ? "Incident" : "Guard");
        LoopRig r;
        r.toTripMoving();
        postponeInTrip(r);
        r.motionStopped();
        if (incident)
        {
            r.handle(Event::tamperA());
            r.expectPosition(State::Incident, Movement::Stopped);
        }
        else
        {
            r.clock.now += 60 * kSec;
            ASSERT_EQ(r.deliverOne(), TimerType::Autosleep);
            r.expectPosition(State::Guard, Movement::Stopped);
        }
        const uint64_t entered = r.clock.now;

        r.drain(8);

        EXPECT_EQ(r.clock.now, entered);
        EXPECT_EQ(r.heartbeats(), 1) << "the owed HEARTBEAT did not go";
        // The cell re-armed a full interval from handling.
        ASSERT_TRUE(r.timers.isArmed(TimerType::Heartbeat));
    }
}
