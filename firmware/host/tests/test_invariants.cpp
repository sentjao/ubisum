// Spec 5.2, section 12, test 13: invariants on random sequences, like FsCheck.
// A fixed seed keeps a failure reproducible.

#include "Rig.h"
#include <gtest/gtest.h>
#include <random>
#include <set>
#include <string>

using namespace ubisum;

namespace {

class Driver {
public:
    explicit Driver(uint32_t seed) : rng_(seed) {}

    // One random step: an event, a reset or a deep sleep.
    std::string step(Rig& r) {
        const int k = pick(100);
        if (k < 2) {
            r.reset(pick(2) == 0 ? ResetReason::Brownout : ResetReason::Watchdog, pick(10) == 0);
            return "reset";
        }
        // Deep sleep only where the scheduler allows it (spec 5.2, section 3):
        // Guard, a stopped incident without a key search, Depleted.
        const State st = r.sm.state();
        const bool deepSleepAllowed =
            r.sm.powerMode() == PowerMode::Depleted || st == State::Guard ||
            (st == State::Incident && r.sm.movement() == Movement::Stopped1Min && !r.auth.isKeySearchActive());
        if (k < 6 && deepSleepAllowed) {
            r.deepSleepWake();
            return "deepSleepWake";
        }
        r.advance(static_cast<uint64_t>(pick(90)));
        const Event e = randomEvent(r);
        const auto consumedBefore = r.timers.consumed;
        r.handle(e);
        expectConsumedOnce(r, e, consumedBefore);
        return eventName(e.type());
    }

private:
    int pick(int n) { return std::uniform_int_distribution<int>(0, n - 1)(rng_); }

    // H2: every Timer notice consumes its entry exactly once, in every
    // position and power mode; other events consume nothing.
    static void expectConsumedOnce(const Rig& r, const Event& e,
                                   const std::array<uint32_t, kTimerTypeCount>& before) {
        for (size_t i = 0; i < kTimerTypeCount; ++i)
        {
            const bool notified = e.type() == EventType::Timer && timerIndex(e.timer().type) == i;
            EXPECT_EQ(r.timers.consumed[i], before[i] + (notified ? 1u : 0u))
                << timerName(static_cast<TimerType>(i));
        }
    }

    Event randomEvent(Rig& r) {
        const AuthOp op = (r.sm.fields().authOp != 0 && pick(5) != 0) ? r.sm.fields().authOp
                                                                    : static_cast<AuthOp>(pick(1000) + 1);
        const CmdSeq seq = r.sm.lastCmdSeq() + 1;
        switch (pick(20)) {
            case 0:  return Event::bindingComplete();
            case 1:
            case 2:  return Event::motionStarted();
            case 3:
            case 4:  return Event::motionStopped();
            case 5:  return Event::movementAllowed(op, pick(2) == 0 ? KeyKind::Token : KeyKind::Phone, 7);
            case 6:  return Event::movementUnverifiable(op);
            case 7:  return pick(2) == 0 ? Event::tamperA() : Event::tamperB();
            case 8:  return Event::batteryLow();
            case 9:  return pick(4) == 0 ? Event::batteryReserve() : Event::batteryRecovered();
            case 10: return Event::otaFinished(static_cast<OtaOutcome>(pick(5)));
            case 11: return Event::command(static_cast<EventType>(
                                static_cast<int>(EventType::CmdStolen) + pick(5)), seq);
            default: return timerEvent(r);
        }
    }

    // Mostly an armed timer at its deadline, sometimes a stale notice: the
    // timer is not armed or its deadline has not come yet.
    Event timerEvent(Rig& r) {
        const auto t = static_cast<TimerType>(pick(static_cast<int>(kTimerTypeCount)));
        if (!r.timers.armed(t) || pick(8) == 0)
            return Event::timer(t);
        if (r.timers.deadline(t) > r.clock.now)
        {
            r.clock.now = r.timers.deadline(t);
        }
        return Event::timer(t);
    }

    std::mt19937 rng_;
};

void checkInvariants(Rig& r, std::set<IncidentId>& open, size_t itemsSeen, int sessionsBefore,
                     const std::string& where) {
    const Position& s = r.sm.position();
    const MachineFields& f = r.sm.fields();
    SCOPED_TRACE(where);

    // Allowed pairs and reasons (4.1, 4.2).
    ASSERT_TRUE(isValidPair(s.state, s.movement)) << stateName(s.state) << "/" << movementName(s.movement);
    ASSERT_TRUE(s.reasons.isValidFor(s.state)) << stateName(s.state) << " " << reasonsText(s.reasons);

    // Every INCIDENT_START is either closed by INCIDENT_CLOSED or the machine
    // is in that incident.
    bool closedOrReport = false;
    for (size_t i = itemsSeen; i < r.outbox.items.size(); ++i) {
        const OutboxItem& item = r.outbox.items[i];
        if (item.type == MessageType::IncidentStart) open.insert(item.incidentId);
        if (item.type == MessageType::IncidentClosed) { open.erase(item.incidentId); closedOrReport = true; }
        if (item.type == MessageType::OtaReport) closedOrReport = true;
    }
    if (s.state == State::Incident) {
        for (IncidentId id : open) ASSERT_EQ(id, f.incidentId) << "an older incident was never closed";
    } else {
        ASSERT_TRUE(open.empty()) << "an incident was left without INCIDENT_CLOSED";
    }

    // Timers.
    if (s.powerMode == PowerMode::Depleted) {
        for (size_t i = 0; i < kTimerTypeCount; ++i)
            ASSERT_FALSE(r.timers.armed(static_cast<TimerType>(i))) << "timer in Depleted";
    } else {
        if (s.state == State::Guard) {
            for (size_t i = 0; i < kTimerTypeCount; ++i) {
                const auto t = static_cast<TimerType>(i);
                if (t == TimerType::Heartbeat || t == TimerType::ParkingFix) continue;
                ASSERT_FALSE(r.timers.armed(t)) << timerName(t) << " armed in Guard";
            }
        }
        if (s.state != State::Setup) {
            ASSERT_TRUE(r.timers.armed(TimerType::Heartbeat)) << "Heartbeat not armed";
        }
    }

    // No radio in Check and Trip, except INCIDENT_CLOSED and OTA_REPORT.
    if ((s.state == State::Check || s.state == State::Trip) && s.powerMode == PowerMode::Normal &&
        r.outbox.sessions > sessionsBefore && !closedOrReport) {
        FAIL() << "session in Check / Trip";
    }

    // No Gnss in a stopped incident: its one point comes with step 0.
    if (s.state == State::Incident && s.movement != Movement::Moving && s.powerMode == PowerMode::Normal) {
        ASSERT_FALSE(r.timers.armed(TimerType::Gnss)) << "Gnss armed in a stopped incident";
    }

    // After STOLEN no key search.
    if (s.state == State::Incident && s.reasons.has(StateReason::Stolen)) {
        ASSERT_EQ(f.authOp, 0u) << "key search with Stolen";
    }

    // The service sees the same search as the machine.
    ASSERT_EQ(r.auth.active, f.authOp);

    ASSERT_EQ(r.count(Counter::PlanOverflow), 0u);
    ASSERT_EQ(r.count(Counter::MachineProgramError), 0u);
}

} // namespace

TEST(Invariants, RandomSequences) {
    for (uint32_t seed = 1; seed <= 20; ++seed) {
        Rig r;
        Driver d(seed);
        r.startFresh();
        r.handle(Event::bindingComplete());
        std::set<IncidentId> open;
        size_t seen = 0;
        for (int i = 0; i < 1000; ++i) {
            const int sessions = r.outbox.sessions;
            const std::string what = d.step(r);
            checkInvariants(r, open, seen, sessions,
                            "seed " + std::to_string(seed) + ", step " + std::to_string(i) + ": " + what);
            if (HasFatalFailure()) return;
            seen = r.outbox.items.size();
        }
    }
}
