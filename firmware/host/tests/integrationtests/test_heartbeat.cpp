// Step 2 of part II: HEARTBEAT without the "postponed" flag (table document,
// draft 3, section 9; review 1, items 8-10; review 2, R6).
//
// These tests run the real machine inside the real event loop (assembly/Assembly.h,
// part II, A5b), with the real TimerService and the real ports: the order in
// which a notice reaches the machine -- after which other event, and whether
// its entry was re-armed or cancelled meanwhile -- is exactly what the rules of
// section 9.1 depend on, and here the loop's own round-robin walk decides it.
//
// The walk follows the port table (event loop spec 6.3, 9.1); the timer port is
// last. After the loop delivers a timer notice the next walk starts at the
// first port, so an event a source posts while the machine handles that notice
// is taken before the next notice -- that is how "the motion comes first" is
// arranged below, with the sensor reacting to its new mode.

#include "assembly/Assembly.h"
#include "assembly/PowerCut.h"
#include "assembly/RigTime.h"
#include "assembly/World.h"
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

constexpr uint64_t kSec = kAsmSec;
// A short interval, so that it comes due inside one trip.
constexpr uint64_t kHeartbeatUs = 120 * kSec;

Assembly::Options shortHeartbeat() {
    Assembly::Options o;
    o.heartbeatUs = kHeartbeatUs;
    return o;
}

struct Rig {
    World w;
    std::unique_ptr<Assembly> a = std::make_unique<Assembly>(w, Assembly::fresh(), shortHeartbeat());

    Assembly& operator*() { return *a; }
    Assembly* operator->() { return a.get(); }

    int heartbeats() const { return w.outbox.countOf(MessageType::Heartbeat); }
    int hellos() const { return w.outbox.countOf(MessageType::Hello); }
    int heartbeatNotices() const { return a->timerTap[TimerType::Heartbeat]; }

    // Message types in the outbox from position `from`, in order.
    std::vector<MessageType> messagesFrom(size_t from) const {
        std::vector<MessageType> v;
        for (size_t i = from; i < w.outbox.items.size(); ++i)
        {
            v.push_back(w.outbox.items[i].type);
        }
        return v;
    }

    // The next time the machine sets the sensor for Guard (the entry into
    // Guard), the sensor's driver posts `e` -- while the machine is still
    // handling the event that led there.
    void onGuardEntryPost(const Event& e) {
        a->sensor.onSetMode = [this, e](SensorMode m, SensorProfile p) {
            if (m != SensorMode::WaitStart || p != SensorProfile::Guard)
                return;
            Assembly& assembly = *a;
            const Event ev = e;               // Copied out first: clearing the hook
            assembly.sensor.onSetMode = nullptr;  // destroys this lambda and its captures.
            assembly.post(ev);
        };
    }

    // A reset: the power goes before the loop hands the machine its next
    // timer notice in Guard; RTC memory and RAM are lost, NVS stays.
    void resetBeforeNextNotice() {
        a->crumb.onBegin = [](EventType t, State s, Movement, PowerMode) {
            if (t == EventType::Timer && s == State::Guard)
            {
                throw PowerCut{};
            }
        };
    }
    void rebootAfterReset() {
        a.reset();
        w.loseRtc();
        a = std::make_unique<Assembly>(w, Assembly::resetInfo(), shortHeartbeat());
    }
};

// In Trip/Moving, lets the Heartbeat deadline pass there: the HEARTBEAT is
// postponed. TripRecheck (5 min) is later than the 2 min interval, so the trip
// is not interrupted.
void postponeInTrip(Rig& r) {
    ASSERT_EQ(r->sm.state(), State::Trip);
    const int before = r.heartbeatNotices();
    r->advance(kHeartbeatUs / kSec);
    ASSERT_EQ(r.heartbeatNotices(), before + 1);
    ASSERT_EQ(r->sm.state(), State::Trip);
    ASSERT_FALSE(r->ts.isArmed(TimerType::Heartbeat)) << "postponed means not armed";
}

}  // namespace

// Section 9.1: the entry into Guard arms the postponed HEARTBEAT for now. The
// bike starts again before the notice reaches the machine: the notice is
// consumed in Check and the HEARTBEAT is postponed again; after the next
// return to Guard it goes exactly once.
TEST(Heartbeat, GuardEntryThenMotionBeforeNotice) {
    Rig r;
    r->toTripMoving();
    postponeInTrip(r);
    r->post(Event::createMotionStopped());
    r->settle();

    const int notices = r.heartbeatNotices();
    r.onGuardEntryPost(Event::createMotionStarted());   // The sensor fires as Guard sets it.
    r->advance(60);                               // Autosleep -> Guard, armed for now.
    r->expectPosition(State::Check, Movement::Moving);   // The motion came first...
    EXPECT_EQ(r.heartbeatNotices(), notices + 1);        // ...then the notice, in Check.
    EXPECT_EQ(r.heartbeats(), 0);                        // No radio in Check: postponed again.
    EXPECT_FALSE(r->ts.isArmed(TimerType::Heartbeat));

    r->auth.answerFound();
    r->post(Event::createMotionStopped());
    r->settle();
    r->advance(60);                    // Autosleep, then the HEARTBEAT.
    r->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.heartbeats(), 1);
    r->settle();
    EXPECT_EQ(r.heartbeats(), 1);      // Exactly once.
    EXPECT_EQ(r->faults.count(FaultKind::StaleTimerEntry), 0);
}

// Section 9.1: the entry into Incident arms it for now as well. The owner
// closes the incident before the notice: the HEARTBEAT goes in Guard and
// carries the position at handling, not the one at the deadline.
TEST(Heartbeat, IncidentEntryThenCloseBeforeNotice) {
    Rig r;
    r->toTripMoving();
    postponeInTrip(r);
    r->post(Event::createMotionStopped());
    r->settle();

    const size_t first = r.w.outbox.items.size();
    // Both arrive together. The walk takes the tamper port, then -- the
    // notices armed by the entry are laid out meanwhile -- the command port
    // before the timer port. The command names the incident the tamper opens:
    // its number is the first item number that transition takes.
    const IncidentId opened = r.w.outbox.nextSeq;
    r->post(Event::createTamperA());
    r->closeIncident(opened);
    r->settle();

    r->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.heartbeats(), 1);
    const OutboxItem* hb = r.w.outbox.last(MessageType::Heartbeat);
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
    for (const bool depleted : {false, true})
    {
        SCOPED_TRACE(depleted ? "Depleted" : "reset");
        Rig r;
        r->toTripMoving();
        postponeInTrip(r);
        r->post(Event::createMotionStopped());
        r->settle();

        const int hellos = r.hellos();
        if (depleted)
        {
            // The power service posts as Guard is entered: taken before the
            // notice, it cancels every timer; the notice is then stale.
            r.onGuardEntryPost(Event::createBatteryReserve());
            r->advance(60);
            EXPECT_EQ(r->sm.powerMode(), PowerMode::Depleted);
            EXPECT_EQ(r.heartbeats(), 0);
            r->post(Event::createBatteryRecovered());
            r->settle();
        }
        else
        {
            // Autosleep is handled and Guard entered; the power goes before
            // the HEARTBEAT notice reaches the machine.
            r.resetBeforeNextNotice();
            const uint64_t autosleepAt = r->w.clock.now + 60 * kSec;
            r->advance(60);
            ASSERT_TRUE(r->powerCut);
            ASSERT_EQ(r->sm.state(), State::Guard);
            EXPECT_EQ(r.heartbeats(), 0);
            r.w.clock.now = autosleepAt;
            r.rebootAfterReset();
            r->settle();
        }

        r->expectPosition(State::Guard, Movement::Stopped);
        EXPECT_EQ(r.hellos(), hellos + 1);
        ASSERT_TRUE(r->ts.isArmed(TimerType::Heartbeat));
        EXPECT_EQ(r->ts.nextDeadline(), r->w.clock.now + kHeartbeatUs);
        r->settle();
        EXPECT_EQ(r.heartbeats(), 0) << "a HEARTBEAT right after the HELLO";
    }
}

// A short movement in Check while the HEARTBEAT is postponed: START and CLOSED
// in one plan, then the HEARTBEAT -- after them, with the incident closed.
// Guard sleeps; the motion wakes it 10 s before the deadline.
TEST(Heartbeat, ShortIncidentBatchBeforeDeferredHeartbeat) {
    Rig r;
    r->toGuard();
    const std::optional<SleepPlan> asleep = r->settle();
    ASSERT_TRUE(asleep.has_value());
    ASSERT_TRUE(r->last.closeAndCheck(*asleep));
    r.a.reset();
    r.w.clock.now += kHeartbeatUs - 10 * kSec;
    r.a = std::make_unique<Assembly>(r.w, Assembly::deepSleepWake(), shortHeartbeat());

    r->post(Event::createMotionStarted());   // Check, 10 s before the deadline.
    r->settle();
    r->advance(5);
    r->post(Event::createMotionStopped());   // Moved 5 s: a short movement.
    r->settle();
    r->advance(5);                     // The deadline in Check: postponed.
    ASSERT_EQ(r.heartbeatNotices(), 1);
    ASSERT_EQ(r.heartbeats(), 0);

    const size_t first = r.w.outbox.items.size();
    r->advance(30);                    // CheckLimit: short, Guard; then the HEARTBEAT.
    r->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.messagesFrom(first),
              (std::vector<MessageType>{MessageType::IncidentStart, MessageType::IncidentClosed,
                                        MessageType::Heartbeat}));
    const OutboxItem* hb = r.w.outbox.last(MessageType::Heartbeat);
    ASSERT_NE(hb, nullptr);
    EXPECT_EQ(hb->incidentId, 0u);
    EXPECT_EQ(r.w.diagnostics[Counter::ShortIncidents], 1u);
}

// Section 9.3, items 1 and 2: in a trip longer than the interval the timer
// fires once and is not re-armed -- no repeated work; the next deadline is a
// full interval from the handling in Guard, not from the old deadline.
TEST(Heartbeat, LongTripDefersOnceAndRearmsFromHandling) {
    Rig r;
    r->toTripMoving();
    const uint64_t due = r->w.clock.now + kHeartbeatUs;
    for (int i = 0; i < 4; ++i)     // 20 minutes: TripRecheck every 5 min.
    {
        r->advance(300);
        r->expectPosition(State::Check, Movement::Moving);
        r->auth.answerFound();
        r->settle();
    }
    EXPECT_EQ(r.heartbeatNotices(), 1) << "the timer worked more than once in the trip";
    EXPECT_EQ(r.heartbeats(), 0);
    EXPECT_FALSE(r->ts.isArmed(TimerType::Heartbeat));

    r->post(Event::createMotionStopped());
    r->settle();
    r->advance(60);                    // Autosleep, then the HEARTBEAT at once.
    r->expectPosition(State::Guard, Movement::Stopped);
    EXPECT_EQ(r.heartbeats(), 1);
    const uint64_t handled = r->w.clock.now;
    EXPECT_GT(handled, due);
    r->ts.cancel(TimerType::ParkingFix);  // Only Heartbeat left in the table.
    EXPECT_EQ(r->ts.nextDeadline(), handled + kHeartbeatUs);
}

// R6 (review 2): after entering Guard or Incident with a HEARTBEAT owed, the
// loop yields the HEARTBEAT without the clock moving on to the next interval.
// If the entry armed a full interval instead of 0, the timer would be armed
// and the debt would hang unnoticed.
TEST(Heartbeat, DeferredObligationDrainsWithoutAdvancingToNextInterval) {
    for (const bool incident : {false, true})
    {
        SCOPED_TRACE(incident ? "Incident" : "Guard");
        Rig r;
        r->toTripMoving();
        postponeInTrip(r);
        r->post(Event::createMotionStopped());
        r->settle();
        uint64_t entered = 0;
        if (incident)
        {
            r->post(Event::createTamperA());
            entered = r->w.clock.now;
            r->settle();
            r->expectPosition(State::Incident, Movement::Stopped);
        }
        else
        {
            entered = r->w.clock.now + 60 * kSec;   // Autosleep
            r->advance(60);
            r->expectPosition(State::Guard, Movement::Stopped);
        }

        EXPECT_EQ(r->w.clock.now, entered);
        EXPECT_EQ(r.heartbeats(), 1) << "the owed HEARTBEAT did not go";
        // The cell re-armed a full interval from handling.
        ASSERT_TRUE(r->ts.isArmed(TimerType::Heartbeat));
    }
}
