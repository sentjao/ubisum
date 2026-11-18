// The dispatch of the table machine (table document, draft 3, sections 3, 4
// and 14). White-box: these tests see the core's private headers. The
// expected lists are written here by hand, not taken from the production
// table or from columnOf() / keyOf() themselves.

#include "Column.h"
#include "Ctx.h"
#include "EventKey.h"
#include "Plan.h"
#include "Rig.h"
#include <algorithm>
#include <gtest/gtest.h>
#include <iterator>
#include <optional>
#include <set>
#include <string>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

Position at(State s, Movement m, PowerMode p = PowerMode::Normal) {
    Position pos;
    pos.state = s;
    pos.movement = m;
    pos.powerMode = p;
    return pos;
}

constexpr State kStates[] = {State::Setup, State::Guard, State::Check, State::Trip, State::Incident, State::Service};
constexpr Movement kMovements[] = {Movement::Stopped, Movement::Moving, Movement::Stopped1Min};

// Spec 5.2, section 4.1: the ten allowed pairs and their columns.
std::optional<Column> expectedColumn(State s, Movement m) {
    struct Pair { State s; Movement m; Column c; };
    const Pair pairs[] = {
        {State::Setup,    Movement::Stopped,     Column::Setup},
        {State::Guard,    Movement::Stopped,     Column::Guard},
        {State::Check,    Movement::Moving,      Column::CheckMoving},
        {State::Check,    Movement::Stopped,     Column::CheckStopped},
        {State::Trip,     Movement::Moving,      Column::TripMoving},
        {State::Trip,     Movement::Stopped,     Column::TripStopped},
        {State::Incident, Movement::Moving,      Column::IncidentMoving},
        {State::Incident, Movement::Stopped,     Column::IncidentStopped},
        {State::Incident, Movement::Stopped1Min, Column::IncidentStopped1Min},
        {State::Service,  Movement::Stopped,     Column::Service},
    };
    for (const Pair& p : pairs)
    {
        if (p.s == s && p.m == m)
            return p.c;
    }
    return std::nullopt;
}

} // namespace

TEST(Dispatch, ColumnOfMatchesEveryPosition) {
    int valid = 0;
    for (State s : kStates)
    {
        for (Movement m : kMovements)
        {
            SCOPED_TRACE(std::string(stateName(s)) + "/" + movementName(m));
            const std::optional<Column> expected = expectedColumn(s, m);
            EXPECT_EQ(columnOf(at(s, m)), expected);
            EXPECT_EQ(expected.has_value(), isValidPair(s, m));
            if (expected)
            {
                ++valid;
            }
            // Depleted wins over the pair, a broken one included: a freeze.
            EXPECT_EQ(columnOf(at(s, m, PowerMode::Depleted)), Column::Depleted);
        }
    }
    EXPECT_EQ(valid, 10);
}

TEST(Dispatch, KeyOfCoversEveryEventAndTimer) {
    struct Case { Event event; EventKey key; };
    const Case cases[] = {
        {Event::createBindingComplete(),                         EventKey::BindingComplete},
        {Event::createMotionStarted(),                           EventKey::MotionStarted},
        {Event::createMotionStopped(),                           EventKey::MotionStopped},
        {Event::createMovementAllowed(1, KeyKind::Token, 7),     EventKey::MovementAllowed},
        {Event::createMovementUnverifiable(1),                   EventKey::MovementUnverifiable},
        {Event::createTamperA(),                                 EventKey::TamperA},
        {Event::createTamperB(),                                 EventKey::TamperB},
        {Event::createBatteryReserve(),                          EventKey::BatteryReserve},
        {Event::createBatteryRecovered(),                        EventKey::BatteryRecovered},
        {Event::createOtaFinished(OtaOutcome::Error),            EventKey::OtaFinished},
        {Event::createCommand(EventType::CmdStolen, 1),          EventKey::CmdStolen},
        {Event::createCloseIncident(1, 5),                       EventKey::CmdCloseIncident},
        {Event::createCommand(EventType::CmdSetConfig, 1),       EventKey::CmdSetConfig},
        {Event::createCommand(EventType::CmdOta, 1),             EventKey::CmdOta},
        {Event::createExternalPowerConnected(),                  EventKey::ExternalPowerConnected},
        {Event::createExternalPowerDisconnected(),               EventKey::ExternalPowerDisconnected},
        {Event::createFaultRecorded(),                           EventKey::FaultRecorded},
        {Event::createCloseStolen(1, 5),                         EventKey::CmdCloseStolen},
        {Event::createRefused(1, {NackReason::UnknownCommand, InvalidReason::Undecodable, 0}), EventKey::CmdRefused},
        {Event::createTimer(TimerType::CheckLimit),              EventKey::TimerCheckLimit},
        {Event::createTimer(TimerType::TripRecheck),             EventKey::TimerTripRecheck},
        {Event::createTimer(TimerType::Autosleep),               EventKey::TimerAutosleep},
        {Event::createTimer(TimerType::ParkingFix),              EventKey::TimerParkingFix},
        {Event::createTimer(TimerType::Heartbeat),               EventKey::TimerHeartbeat},
        {Event::createTimer(TimerType::Gnss),                    EventKey::TimerGnss},
        {Event::createTimer(TimerType::IncidentTx),              EventKey::TimerIncidentTx},
        {Event::createTimer(TimerType::Still),                   EventKey::TimerStill},
        {Event::createTimer(TimerType::MovementConfirm),         EventKey::TimerMovementConfirm},
        {Event::createTimer(TimerType::OtaTimeout),              EventKey::TimerOtaTimeout},
        {Event::createTimer(TimerType::FaultReport),             EventKey::TimerFaultReport},
    };
    // One case per row: every key once, none left out, none shared.
    ASSERT_EQ(std::size(cases), kEventKeyCount);
    std::set<EventKey> seen;
    for (const Case& c : cases)
    {
        SCOPED_TRACE(eventName(c.event.type()));
        EXPECT_EQ(keyOf(c.event), c.key);
        EXPECT_TRUE(seen.insert(keyOf(c.event)).second) << "two events share a key";
    }
    EXPECT_EQ(seen.size(), kEventKeyCount);
}

// A transition into the same state is a program error (section 4): refused
// before anything is changed -- no exit or entry actions, nothing in the plan,
// the position and the time of entry as they were. The guard detects, it
// does not roll back: what the cell records after go() is kept.
TEST(Transition, SameStateGoLeavesTransitionStateAndPlanUntouched) {
    Rig r;
    r.toIncidentStopped();
    r.advance(5);
    const Position before = r.sm.position();
    const MachineFields f0 = r.sm.fields();
    const uint32_t ignored0 = r.count(Counter::IgnoredEvents);
    r.journal.clear();

    Plan plan;
    Ctx ctx(r.sm, plan, nullptr);
    ctx.go(State::Incident, Movement::Moving, StateReason::Motion);

    EXPECT_EQ(r.faultSink.count(FaultKind::StateMachineError), 1);
    EXPECT_EQ(r.faultSink.lastDetail(FaultKind::StateMachineError),
              static_cast<uint16_t>(StateMachineErrorKind::TransitionToSameState));
    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0);
    EXPECT_TRUE(std::any_of(r.log.lines.begin(), r.log.lines.end(),
                            [](const std::string& l) { return l.rfind("E ", 0) == 0 && l.find("same state") != std::string::npos; }))
        << "no error line";
    const Position after = r.sm.position();
    EXPECT_EQ(after.state, before.state);
    EXPECT_EQ(after.movement, before.movement);
    EXPECT_EQ(after.reasons, before.reasons);
    EXPECT_EQ(after.primaryReason, before.primaryReason);
    const MachineFields& f = r.sm.fields();
    EXPECT_EQ(f.stateEnteredUs, f0.stateEnteredUs);
    EXPECT_EQ(f.incidentId, f0.incidentId) << "exit/entry ran: a new incident";
    EXPECT_EQ(f.movementConfirmed, f0.movementConfirmed);
    EXPECT_EQ(f.incidentTxStep, f0.incidentTxStep);
    // Nothing recorded for commit().
    EXPECT_EQ(plan.armCount, 0u);
    EXPECT_EQ(plan.cancelTimers, 0u);
    EXPECT_FALSE(plan.cancelAllTimers);
    EXPECT_EQ(plan.messageCount, 0u);
    EXPECT_EQ(plan.requestCheck, 0u);
    EXPECT_EQ(plan.cancelAuth, 0u);
    EXPECT_FALSE(plan.session);
    EXPECT_TRUE(r.journal.calls.empty()) << r.journal.dump();

    // The cell goes on in the old position: what it records next is kept.
    ctx.session();
    EXPECT_TRUE(plan.session);
}

// The legitimate same-state change: restore keeps running the entry actions.
TEST(Transition, RestoreIntoTheSameStateRunsEntryActions) {
    Rig r;
    r.toIncidentStopped();
    const IncidentId id = r.sm.fields().incidentId;
    r.journal.clear();

    r.reset();

    EXPECT_EQ(r.sm.state(), State::Incident);
    EXPECT_EQ(r.sm.fields().incidentId, id) << "restore keeps the number";
    EXPECT_TRUE(r.journal.has("arm(IncidentTx")) << r.journal.dump();
    EXPECT_EQ(r.faultSink.count(FaultKind::StateMachineError), 0);
}
