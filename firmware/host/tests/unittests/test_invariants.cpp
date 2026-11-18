// Spec 5.2, section 12, test 13: invariants on random sequences, like FsCheck.
// A fixed seed keeps a failure reproducible.

#include "Rig.h"
#include <gtest/gtest.h>
#include <array>
#include <random>
#include <set>
#include <string>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

// Every command the processor can hand to the machine.
constexpr std::array<EventType, 6> kCommands{EventType::CmdStolen,  EventType::CmdCloseIncident,
                                             EventType::CmdSetConfig, EventType::CmdOta,
                                             EventType::CmdCloseStolen, EventType::CmdRefused};

class Driver {
public:
    explicit Driver(uint32_t seed) : rng_(seed) {}

    // The reference model of the HEARTBEAT debt (table document, draft 3,
    // section 9.4; review 1, item 9): a debt appears when the Heartbeat
    // deadline is consumed in Check, Trip or Service, where there is no radio,
    // and is paid by a HEARTBEAT or a HELLO in the outbox. Without the model
    // the relaxed invariant ("not armed is allowed there") would let an
    // accidental cancel of the timer pass.
    bool heartbeatDebt = false;

    // One random step: an event, a reset or a deep sleep.
    std::string step(Rig& r) {
        const size_t itemsBefore = r.outbox.items.size();
        std::string what = stepOnce(r);
        for (size_t i = itemsBefore; i < r.outbox.items.size(); ++i) {
            const MessageType t = r.outbox.items[i].type;
            if (t == MessageType::Heartbeat || t == MessageType::Hello)
            {
                heartbeatDebt = false;
            }
        }
        return what;
    }

private:
    std::string stepOnce(Rig& r) {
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
            (st == State::Incident && r.sm.movement() == Movement::Stopped1Min && !r.auth.isSearching());
        if (k < 6 && deepSleepAllowed) {
            r.deepSleepWake();
            return "deepSleepWake";
        }
        r.advance(static_cast<uint64_t>(pick(90)));
        const Event e = randomEvent(r);
        const auto consumedBefore = r.timers.consumed;
        const bool heartbeatTaken = isHeartbeatNotice(e) && r.timers.armed(TimerType::Heartbeat) &&
                                    r.timers.deadline(TimerType::Heartbeat) <= r.clock.now + kExpiryToleranceUs;
        const bool noRadio = r.sm.powerMode() == PowerMode::Normal &&
                             (st == State::Check || st == State::Trip || st == State::Service);
        r.handle(e);
        expectConsumedOnce(r, e, consumedBefore);
        if (heartbeatTaken && noRadio)
        {
            heartbeatDebt = true;
        }
        return eventName(e.type());
    }

    static bool isHeartbeatNotice(const Event& e) {
        return e.type() == EventType::Timer && e.timer().type == TimerType::Heartbeat;
    }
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
            case 0:  return Event::createBindingComplete();
            case 1:
            case 2:  return Event::createMotionStarted();
            case 3:
            case 4:  return Event::createMotionStopped();
            case 5:  return Event::createMovementAllowed(op, pick(2) == 0 ? KeyKind::Token : KeyKind::Phone, 7);
            case 6:  return Event::createMovementUnverifiable(op);
            case 7:  return pick(2) == 0 ? Event::createTamperA() : Event::createTamperB();
            case 8:  return Event::createBatteryRecovered();
            case 9:  return pick(4) == 0 ? Event::createBatteryReserve() : Event::createBatteryRecovered();
            case 10: return Event::createOtaFinished(static_cast<OtaOutcome>(pick(5)));
            case 11:
                // The command processor gives the machine no command in Depleted.
                if (r.sm.powerMode() == PowerMode::Depleted)
                    return timerEvent(r);
                return commandEvent(kCommands[static_cast<size_t>(pick(static_cast<int>(kCommands.size())))], seq,
                                    r.sm.fields().incidentId);
            case 12:
                // A fault: the record now holds something, sometimes urgent;
                // sometimes the sending side has emptied it meanwhile.
                r.faults.outstanding = pick(4) != 0;
                r.faults.newDegrading = r.faults.outstanding && pick(3) == 0;
                return Event::createFaultRecorded();
            default: return timerEvent(r);
        }
    }

    // Mostly an armed timer at its deadline, sometimes a stale notice: the
    // timer is not armed or its deadline has not come yet.
    Event timerEvent(Rig& r) {
        const auto t = static_cast<TimerType>(pick(static_cast<int>(kTimerTypeCount)));
        if (!r.timers.armed(t) || pick(8) == 0)
            return Event::createTimer(t);
        if (r.timers.deadline(t) > r.clock.now)
        {
            r.clock.now = r.timers.deadline(t);
        }
        return Event::createTimer(t);
    }

    std::mt19937 rng_;
};

void checkInvariants(Rig& r, std::set<IncidentId>& open, size_t itemsSeen, int sessionsBefore,
                     bool heartbeatDebt, const std::string& where) {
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
                // FaultReport too (Ch3 16): a report due in Guard.
                if (t == TimerType::Heartbeat || t == TimerType::ParkingFix || t == TimerType::FaultReport)
                    continue;
                ASSERT_FALSE(r.timers.armed(t)) << timerName(t) << " armed in Guard";
            }
        }
        // Heartbeat (draft 3, section 9.4): checked after a finished commit().
        const bool hb = r.timers.armed(TimerType::Heartbeat);
        switch (s.state) {
            case State::Setup:
                ASSERT_FALSE(hb) << "Heartbeat armed in Setup";
                break;
            case State::Guard:
            case State::Incident:
                ASSERT_TRUE(hb) << "Heartbeat not armed where there is radio";
                if (heartbeatDebt)
                {
                    // A postponed one goes at once, not an interval later (R6).
                    ASSERT_LE(r.timers.deadline(TimerType::Heartbeat), r.clock.now)
                        << "a postponed HEARTBEAT was armed for later";
                }
                break;
            case State::Check:
            case State::Trip:
            case State::Service:
                ASSERT_TRUE(hb || heartbeatDebt) << "Heartbeat lost: not armed and no debt";
                break;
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
    ASSERT_EQ(r.faultSink.count(FaultKind::StateMachineError), 0);
    ASSERT_EQ(r.faultSink.count(FaultKind::ContractViolation), 0);
}

} // namespace

TEST(Invariants, RandomSequences) {
    for (uint32_t seed = 1; seed <= 20; ++seed) {
        Rig r;
        Driver d(seed);
        r.startFresh();
        r.handle(Event::createBindingComplete());
        std::set<IncidentId> open;
        size_t seen = 0;
        for (int i = 0; i < 1000; ++i) {
            const int sessions = r.outbox.sessions;
            const std::string what = d.step(r);
            checkInvariants(r, open, seen, sessions, d.heartbeatDebt,
                            "seed " + std::to_string(seed) + ", step " + std::to_string(i) + ": " + what);
            if (HasFatalFailure()) return;
            seen = r.outbox.items.size();
        }
    }
}
