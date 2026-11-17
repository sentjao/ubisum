#include "StateActions.h"
#include "../TableCheck.h"

namespace ubisum::transitions {

namespace {

// A forgotten kStateCount update fails the build: a new State has no case here.
constexpr bool isLastState(State s) {
    switch (s) {
        case State::Setup:
        case State::Guard:
        case State::Check:
        case State::Trip:
        case State::Incident:
            return false;
        case State::Service:
            return true;
    }
    return false;
}
static_assert(isLastState(static_cast<State>(kStateCount - 1)), "kStateCount is out of date");

// --- Exit (spec 5.2, section 9.3, column "on exit") ---

void exitSetup(Ctx& /*c*/) {}

void exitGuard(Ctx& c) {
    c.cancel(TimerType::ParkingFix);
    c.cancelPositioning();  // A fix in progress, if any (finding N18).
}

void exitCheck(Ctx& c) {
    c.stopKeySearch();
}

void exitTrip(Ctx& c) {
    c.cancel(TimerType::TripRecheck);
    c.cancel(TimerType::Autosleep);
}

void exitIncident(Ctx& c) {
    MachineFields& f = c.st();
    c.cancel(TimerType::Gnss);
    c.cancel(TimerType::IncidentTx);
    c.cancel(TimerType::Still);
    c.cancel(TimerType::MovementConfirm);
    c.stopKeySearch();
    f.incidentId = 0;
    f.movementConfirmed = false;
    f.incidentTxStep = 0;
}

void exitService(Ctx& c) {
    c.cancel(TimerType::OtaTimeout);
    c.abortUpdate();
}

// --- Entry (spec 5.2, section 9.3, column "on entry"). The sensor mode follows
// the axes and is set by commit(); Heartbeat is armed by Ctx after the entry
// action (Ctx::armHeartbeatOnEntry), the same rule for every state. ---

void enterSetup(Ctx& /*c*/, State /*from*/, Entry /*entry*/, bool /*confirmedIfStopped*/) {}

void enterGuard(Ctx& c, State from, Entry entry, bool /*confirmedIfStopped*/) {
    if (entry == Entry::Normal && from == State::Trip)
    {
        c.arm(TimerType::ParkingFix, c.config().parkingFixDelayUs);
    }
}

// Check is always entered moving; the limit is armed once per entry.
void enterCheck(Ctx& c, State /*from*/, Entry /*entry*/, bool /*confirmedIfStopped*/) {
    c.startKeySearch();
    c.count(Counter::ChecksTotal);
}

void enterTrip(Ctx& c, State /*from*/, Entry /*entry*/, bool /*confirmedIfStopped*/) {
    const MachineConfig& cfg = c.config();
    if (c.isMoving())
    {
        c.arm(TimerType::TripRecheck, cfg.tripRecheckUs);
    }
    else
    {
        c.arm(TimerType::Autosleep, cfg.autoSleepDelayUs);
    }
}

// A new incident: its number and whether the movement is long enough. On
// restore, the number and movementConfirmed come from the snapshot.
void startNewIncident(Ctx& c, bool confirmedIfStopped) {
    MachineFields& f = c.st();
    const MachineConfig& cfg = c.config();
    f.incidentId = c.takeIncidentNumber();
    if (!c.isMoving())
    {
        f.movementConfirmed = confirmedIfStopped;
        return;
    }
    // Spec 5.2, section 4.4: set by the fact.
    const uint64_t now = c.now();
    const uint64_t elapsed =
        (f.motionStartValid && now >= f.motionStartedUs) ? now - f.motionStartedUs : 0;
    if (elapsed >= cfg.consistentMovementUs)
    {
        f.movementConfirmed = true;
    }
    else
    {
        f.movementConfirmed = false;
        c.arm(TimerType::MovementConfirm, cfg.consistentMovementUs - elapsed);
    }
}

void enterIncident(Ctx& c, State /*from*/, Entry entry, bool confirmedIfStopped) {
    MachineFields& f = c.st();
    if (entry == Entry::Normal)
    {
        startNewIncident(c, confirmedIfStopped);
    }

    f.incidentTxStep = 0;  // The ladder starts over (finding N7).
    if (c.pos().movement == Movement::Stopped)
    {
        c.arm(TimerType::Still, kStillUs);
    }

    // A track point on the move; a stopped bike gets its one point with the
    // first step of the ladder (IncidentTx).
    if (c.isMoving())
    {
        if (auto d = c.gnssDelayUs())
        {
            c.arm(TimerType::Gnss, *d);
        }
    }
    if (auto d = c.incidentTxDelayUs(f.incidentTxStep))
    {
        c.arm(TimerType::IncidentTx, *d);
    }

    OutboxItem start = c.item(MessageType::IncidentStart);
    if (entry == Entry::Normal)
    {
        // A new incident's number is its INCIDENT_START's. A restore repeats
        // the START under the old number, with a new item number.
        start.seq = f.incidentId;
    }
    start.movementConfirmed = f.movementConfirmed;
    start.keySeenAgoS = c.keySeenAgoS();
    c.enqueue(start);
    c.session();
}

// OtaTimeout is armed by the OTA command together with startUpdate().
void enterService(Ctx& /*c*/, State /*from*/, Entry /*entry*/, bool /*confirmedIfStopped*/) {}

// --- The tables ---

using ExitRow  = table::Row<State, ExitAction, 1>;
using EntryRow = table::Row<State, EntryAction, 1>;

constexpr ExitRow kExitRows[] = {
    {State::Setup,    {exitSetup}},
    {State::Guard,    {exitGuard}},
    {State::Check,    {exitCheck}},
    {State::Trip,     {exitTrip}},
    {State::Incident, {exitIncident}},
    {State::Service,  {exitService}},
};

constexpr EntryRow kEntryRows[] = {
    {State::Setup,    {enterSetup}},
    {State::Guard,    {enterGuard}},
    {State::Check,    {enterCheck}},
    {State::Trip,     {enterTrip}},
    {State::Incident, {enterIncident}},
    {State::Service,  {enterService}},
};

constexpr auto kExit = table::build<State, Action, ExitAction, kStateCount, 1>(kExitRows);
static_assert(table::isValid<kExit.error.problem, kExit.error.row, kExit.error.column>);

constexpr auto kEntry = table::build<State, Action, EntryAction, kStateCount, 1>(kEntryRows);
static_assert(table::isValid<kEntry.error.problem, kEntry.error.row, kEntry.error.column>);

} // namespace

ExitAction exitActionFor(State s) {
    return kExit.cells[static_cast<std::size_t>(s)][0];
}

EntryAction entryActionFor(State s) {
    return kEntry.cells[static_cast<std::size_t>(s)][0];
}

} // namespace ubisum::transitions
