// Behaviour that the table refactoring must keep (table document, draft 3,
// sections 4 and 14). Written and green on the code BEFORE the refactoring:
//
// - MovementChange: the seven cells where the movement changes WITHIN a state.
//   They change the movement only; what the state started on entry goes on.
//   A cell that went through a transition instead (exit + entry into the same
//   state) would start a new key search or a new incident at a traffic light.
//   The common sign of "no transition" is an unchanged stateEnteredUs: every
//   transition writes it.
//
// - Matrix.ForcedTimersReachTheirCells: the matrix test sends a timer that the
//   starting position never arms, so consume() drops it before the cell (H2).
//   Here every timer is armed and due first, so the cell itself runs. The
//   expectations are taken from the cells of spec 5.2, section 7.4, not from the
//   existing matrix: a timer the position normally never owns still reaches its
//   specified cell.

#include "Rig.h"
#include <functional>
#include <gtest/gtest.h>
#include <iterator>
#include <string>

using namespace ubisum;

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
    EXPECT_EQ(r.count(Counter::MachineProgramError), 0u);
    c.kept(r, b);
}

INSTANTIATE_TEST_SUITE_P(SevenCells, MovementChange, ::testing::ValuesIn(kMovementCases),
                         [](const ::testing::TestParamInfo<MovementCase>& info) { return std::string(info.param.name); });

// ---------------------------------------------------------------------------

namespace {

enum class Col { Setup, Guard, CheckMoving, CheckStopped, TripMoving, TripStopped,
                 IncMoving, IncStopped, IncStopped1Min, Service };
constexpr int kCols = 10;

const char* colName(Col c) {
    switch (c) {
        case Col::Setup:          return "Setup";
        case Col::Guard:          return "Guard";
        case Col::CheckMoving:    return "Check/Moving";
        case Col::CheckStopped:   return "Check/Stopped";
        case Col::TripMoving:     return "Trip/Moving";
        case Col::TripStopped:    return "Trip/Stopped";
        case Col::IncMoving:      return "Incident/Moving";
        case Col::IncStopped:     return "Incident/Stopped";
        case Col::IncStopped1Min: return "Incident/Stopped1Min";
        case Col::Service:        return "Service";
    }
    return "?";
}

// Incident/Moving with a movement that is not long enough yet: the only
// starting position in which "MovementConfirm" has something to confirm.
void toIncidentMovingUnconfirmed(Rig& r) {
    r.toGuard();
    r.motionStarted();
    r.handle(Event::tamperA());
}

void reach(Rig& r, Col c) {
    switch (c) {
        case Col::Setup:          r.startFresh(); break;
        case Col::Guard:          r.toGuard(); break;
        case Col::CheckMoving:    r.toCheckMoving(); break;
        case Col::CheckStopped:   r.toCheckStopped(); break;
        case Col::TripMoving:     r.toTripMoving(); break;
        case Col::TripStopped:    r.toTripStopped(); break;
        case Col::IncMoving:      toIncidentMovingUnconfirmed(r); break;
        case Col::IncStopped:     r.toIncidentStopped(); break;
        case Col::IncStopped1Min: r.toIncidentStopped1Min(); break;
        case Col::Service:        r.toService(); break;
    }
}

// The expected cell. Effects that prove the cell itself ran are checked
// explicitly, not only "handled".
enum class Effect { None, ParkingPoint, TrackPoint, MovementConfirmed, SearchGaveUp,
                    HeartbeatSent, HeartbeatPostponed };

struct Cell {
    enum Kind { Ign, Same, To } kind;
    State    state = State::Setup;
    Movement movement = Movement::Stopped;
    Effect   effect = Effect::None;
};
constexpr Cell I{Cell::Ign};
constexpr Cell Q{Cell::Same};
constexpr Cell q(Effect e) { return Cell{Cell::Same, State::Setup, Movement::Stopped, e}; }
constexpr Cell to(State s, Movement m) { return Cell{Cell::To, s, m}; }

constexpr Movement Mv = Movement::Moving;
constexpr Movement St = Movement::Stopped;
constexpr Movement S1 = Movement::Stopped1Min;
constexpr State Gu = State::Guard;
constexpr State Ch = State::Check;
constexpr State In = State::Incident;

struct TimerRow {
    TimerType timer;
    Cell      cells[kCols];
};

// Columns: Setup, Guard, Check/Moving, Check/Stopped, Trip/Moving, Trip/Stopped,
// Incident/Moving, Incident/Stopped, Incident/Stopped1Min, Service.
// Notes of spec 5.2, section 7.4 in brackets.
const TimerRow kForcedTimers[] = {
    // (10, 19) Check without a key; in an incident the search gives up. The
    // stopped check moved 25 s, more than consistentMovementS: not short.
    {TimerType::CheckLimit,      {I, I, to(In,Mv), to(In,St), I, I,
                                  q(Effect::SearchGaveUp), q(Effect::SearchGaveUp), q(Effect::SearchGaveUp), I}},
    {TimerType::TripRecheck,     {I, I, I, I, to(Ch,Mv), I, I, I, I, I}},                    // (20)
    {TimerType::Autosleep,       {I, I, I, I, I, to(Gu,St), I, I, I, I}},                    // (21)
    {TimerType::ParkingFix,      {I, q(Effect::ParkingPoint), I, I, I, I, I, I, I, I}},      // (22)
    // (23) Draft 3, section 9.1: sent where there is radio; elsewhere postponed
    // -- consumed and not re-armed.
    {TimerType::Heartbeat,       {I, q(Effect::HeartbeatSent),
                                  q(Effect::HeartbeatPostponed), q(Effect::HeartbeatPostponed),
                                  q(Effect::HeartbeatPostponed), q(Effect::HeartbeatPostponed),
                                  q(Effect::HeartbeatSent), q(Effect::HeartbeatSent), q(Effect::HeartbeatSent),
                                  q(Effect::HeartbeatPostponed)}},
    // (24) A track point on the move; a stopped incident has its point at step 0.
    {TimerType::Gnss,            {I, I, I, I, I, I, q(Effect::TrackPoint), I, I, I}},
    {TimerType::IncidentTx,      {I, I, I, I, I, I, Q, Q, Q, I}},                            // (24)
    {TimerType::Still,           {I, I, I, I, I, I, I, to(In,S1), I, I}},                    // (8)
    {TimerType::MovementConfirm, {I, I, I, I, I, I, q(Effect::MovementConfirmed), I, I, I}}, // (32)
    {TimerType::OtaTimeout,      {I, I, I, I, I, I, I, I, I, to(Gu,St)}},                    // (33)
    // Ch3 10.3 (2): with nothing in the fault record the report cell does
    // nothing; where there is no radio it postpones. Handled either way. The
    // report itself: FaultReport.* in test_faultreport.cpp.
    {TimerType::FaultReport,     {I, Q, Q, Q, Q, Q, Q, Q, Q, Q}},
};

} // namespace

TEST(Matrix, ForcedTimersReachTheirCells) {
    ASSERT_EQ(std::size(kForcedTimers), kTimerTypeCount);

    for (const TimerRow& row : kForcedTimers) {
        for (int i = 0; i < kCols; ++i) {
            const Col col = static_cast<Col>(i);
            const Cell& cell = row.cells[i];
            Rig r;
            reach(r, col);
            const State s0 = r.sm.state();
            const Movement m0 = r.sm.movement();
            const uint32_t ignored0 = r.count(Counter::IgnoredEvents);
            const uint32_t gaveUp0 = r.count(Counter::KeySearchStopped);
            const bool confirmed0 = r.sm.fields().movementConfirmed;
            // Armed and due now: consume() succeeds, the cell runs.
            r.timers.table[timerIndex(row.timer)] = FakeTimers::Entry{true, r.clock.now};
            r.journal.clear();

            r.handle(Event::timer(row.timer));

            SCOPED_TRACE(std::string(colName(col)) + " + forced " + timerName(row.timer));
            EXPECT_FALSE(r.timers.armed(row.timer) && r.timers.deadline(row.timer) <= r.clock.now)
                << "the due entry was not consumed";
            switch (cell.kind) {
                case Cell::Ign:
                    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0 + 1) << "expected Ign";
                    EXPECT_TRUE(r.journal.calls.empty()) << "Ign with side effects:\n" << r.journal.dump();
                    EXPECT_EQ(r.sm.state(), s0);
                    EXPECT_EQ(r.sm.movement(), m0);
                    break;
                case Cell::Same:
                    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0) << "expected handled";
                    EXPECT_EQ(r.sm.state(), s0);
                    EXPECT_EQ(r.sm.movement(), m0);
                    break;
                case Cell::To:
                    EXPECT_EQ(r.count(Counter::IgnoredEvents), ignored0) << "expected handled";
                    r.expectPosition(cell.state, cell.movement);
                    break;
            }
            switch (cell.effect) {
                case Effect::None:
                    break;
                case Effect::ParkingPoint:
                    EXPECT_TRUE(r.journal.has("captureParkingPoint()")) << r.journal.dump();
                    break;
                case Effect::TrackPoint:
                    EXPECT_TRUE(r.journal.has("requestTrackPoint()")) << r.journal.dump();
                    break;
                case Effect::MovementConfirmed:
                    EXPECT_FALSE(confirmed0) << "the fixture must start unconfirmed";
                    EXPECT_TRUE(r.sm.fields().movementConfirmed);
                    break;
                case Effect::SearchGaveUp:
                    EXPECT_EQ(r.count(Counter::KeySearchStopped), gaveUp0 + 1);
                    break;
                case Effect::HeartbeatSent:
                    EXPECT_TRUE(r.journal.inOrder({"enqueue(Heartbeat", "requestSession()"})) << r.journal.dump();
                    ASSERT_TRUE(r.timers.armed(TimerType::Heartbeat));
                    EXPECT_EQ(r.timers.deadline(TimerType::Heartbeat) - r.clock.now, FakeCommPolicy::kHeartbeatUs);
                    break;
                case Effect::HeartbeatPostponed:
                    EXPECT_TRUE(r.journal.calls.empty()) << r.journal.dump();
                    EXPECT_FALSE(r.timers.armed(TimerType::Heartbeat));
                    break;
            }
            EXPECT_EQ(r.sm.powerMode(), PowerMode::Normal);
            EXPECT_EQ(r.count(Counter::MachineProgramError), 0u);
        }
    }
}
