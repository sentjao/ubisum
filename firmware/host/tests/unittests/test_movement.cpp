// The seven cells where the movement changes WITHIN a state. They change the
// movement only; what the state started on entry goes on. A cell that went
// through a transition instead (exit + entry into the same state) would start
// a new key search or a new incident at a traffic light. The common sign of
// "no transition" is an unchanged stateEnteredUs: every transition writes it.

#include "Rig.h"
#include <functional>
#include <gtest/gtest.h>
#include <string>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

// What a cell that changes only the movement must leave as it was.
struct Before {
    uint64_t   stateEnteredUs;
    AuthOp     authOp;
    bool       checkLimitArmed;
    uint64_t   checkLimitDeadline;
    uint64_t   motionStartedUs;
    uint32_t   checksTotal;
    IncidentId incidentId;
    bool       movementConfirmed;
    uint8_t    incidentTxStep;
    int        incidentStarts;
};

Before before(const Rig& r) {
    const MachineFields& f = r.sm.fields();
    return Before{f.stateEnteredUs, f.authOp, r.timers.armed(TimerType::CheckLimit),
                  r.timers.deadline(TimerType::CheckLimit), f.motionStartedUs,
                  r.count(Counter::ChecksTotal), f.incidentId, f.movementConfirmed,
                  f.incidentTxStep, r.outbox.countOf(MessageType::IncidentStart)};
}

struct MovementCase {
    const char* name;
    std::function<void(Rig&)> reach;   // The starting position.
    std::function<void(Rig&)> act;     // The event.
    State    state;                    // The state stays.
    Movement movement;                 // The new movement.
    std::function<void(const Rig&, const Before&)> kept;  // Cell-specific checks.
};

void keptCheck(const Rig& r, const Before& b) {
    const MachineFields& f = r.sm.fields();
    EXPECT_EQ(f.authOp, b.authOp) << "the key search was restarted";
    EXPECT_TRUE(r.timers.armed(TimerType::CheckLimit));
    EXPECT_EQ(r.timers.deadline(TimerType::CheckLimit), b.checkLimitDeadline) << "the limit moved";
    EXPECT_EQ(f.motionStartedUs, b.motionStartedUs) << "the same movement goes on (note 3)";
    EXPECT_EQ(r.count(Counter::ChecksTotal), b.checksTotal) << "counted as a new check";
}

void keptIncident(const Rig& r, const Before& b) {
    const MachineFields& f = r.sm.fields();
    EXPECT_EQ(f.incidentId, b.incidentId) << "a new incident number";
    EXPECT_EQ(r.outbox.countOf(MessageType::IncidentStart), b.incidentStarts) << "a new INCIDENT_START";
}

const MovementCase kMovementCases[] = {
    {"CheckMovingStops",
     [](Rig& r) { r.toCheckMoving(); r.advance(5); },
     [](Rig& r) { r.motionStopped(); },
     State::Check, Movement::Stopped, keptCheck},
    {"CheckStoppedResumes",
     [](Rig& r) { r.toCheckStopped(); r.advance(1); },
     [](Rig& r) { r.motionStarted(); },
     State::Check, Movement::Moving, keptCheck},
    {"TripMovingStops",
     [](Rig& r) { r.toTripMoving(); r.advance(5); },
     [](Rig& r) { r.motionStopped(); },
     State::Trip, Movement::Stopped,
     [](const Rig& r, const Before&) {
         EXPECT_FALSE(r.timers.armed(TimerType::ParkingFix)) << "Guard was entered";
         EXPECT_FALSE(r.timers.armed(TimerType::TripRecheck));
         EXPECT_TRUE(r.timers.armed(TimerType::Autosleep));
     }},
    {"IncidentMovingStops",
     [](Rig& r) { r.toIncidentMoving(); r.advance(5); },
     [](Rig& r) { r.motionStopped(); },
     State::Incident, Movement::Stopped,
     [](const Rig& r, const Before& b) {
         keptIncident(r, b);
         EXPECT_EQ(r.sm.fields().authOp, b.authOp) << "a key search was interrupted";
     }},
    {"IncidentStoppedStarts",
     [](Rig& r) { r.toIncidentStopped(); r.advance(5); },
     [](Rig& r) { r.motionStarted(); },
     State::Incident, Movement::Moving,
     [](const Rig& r, const Before& b) {
         keptIncident(r, b);
         EXPECT_EQ(r.sm.fields().movementConfirmed, b.movementConfirmed) << "movementConfirmed reset";
     }},
    {"IncidentStopped1MinStarts",
     [](Rig& r) { r.toIncidentStopped1Min(); r.advance(5); },
     [](Rig& r) { r.motionStarted(); },
     State::Incident, Movement::Moving,
     [](const Rig& r, const Before& b) {
         keptIncident(r, b);
         EXPECT_EQ(r.sm.fields().movementConfirmed, b.movementConfirmed) << "movementConfirmed reset";
     }},
    {"IncidentStillOneMinute",
     [](Rig& r) { r.toIncidentStopped(); },
     [](Rig& r) { r.fire(TimerType::Still); },
     State::Incident, Movement::Stopped1Min,
     [](const Rig& r, const Before& b) {
         keptIncident(r, b);
         EXPECT_EQ(r.sm.fields().incidentTxStep, b.incidentTxStep) << "the ladder moved (finding N7)";
     }},
};

class MovementChange : public ::testing::TestWithParam<MovementCase> {};

} // namespace

TEST_P(MovementChange, KeepsState) {
    const MovementCase& c = GetParam();
    Rig r;
    c.reach(r);
    const Before b = before(r);

    c.act(r);

    r.expectPosition(c.state, c.movement);
    EXPECT_EQ(r.sm.fields().stateEnteredUs, b.stateEnteredUs) << "a transition happened";
    EXPECT_EQ(r.faultSink.count(FaultKind::StateMachineError), 0);
    c.kept(r, b);
}

INSTANTIATE_TEST_SUITE_P(SevenCells, MovementChange, ::testing::ValuesIn(kMovementCases),
                         [](const ::testing::TestParamInfo<MovementCase>& info) { return std::string(info.param.name); });
