#pragma once
// The Sibyl's books: the matrix of the state machine spec (5.2, section 7),
// copied BY HAND from the spec -- never from the code of the cells (finding
// 24): otherwise an error of a cell would get into the expectations as well.
//
// One copy, read by two passes: the machine alone (unittests/test_matrix.cpp)
// and the machine inside the real event loop (integrationtests/
// test_assembly.cpp). Each pass reaches the columns and makes the events in
// its own way; the expectations are the same.
//
// Each row is one event; the columns are the ten allowed (State, Movement)
// pairs, as in the spec's matrix.

#include "core/Event.h"
#include "core/Types.h"

namespace ubisum::sibylla {

// The columns.
enum class Col { Setup, Guard, CheckMoving, CheckStopped, TripMoving, TripStopped,
                 IncMoving, IncStopped, IncStopped1Min, Service };
inline constexpr int kCols = 10;

inline const char* colName(Col c) {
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

// The rows: every event type, with Timer split by TimerType.
enum class Ev {
    BindingComplete, MotionStarted, MotionStopped, MovementAllowed, MovementUnverifiable,
    TamperA, TamperB, BatteryLow, BatteryReserve, BatteryRecovered, OtaFinished,
    CheckLimit, TripRecheck, Autosleep, ParkingFix, Heartbeat, Gnss, IncidentTx, Still,
    MovementConfirm, OtaTimeout,
    CmdStolen, CmdCloseIncident, CmdSetConfig, CmdOta, CmdPing,
    ExternalPowerConnected, ExternalPowerDisconnected,
    FaultRecorded, FaultReport,
};

inline const char* evName(Ev e) {
    switch (e) {
        case Ev::BindingComplete:      return "BindingComplete";
        case Ev::MotionStarted:        return "MotionStarted";
        case Ev::MotionStopped:        return "MotionStopped";
        case Ev::MovementAllowed:      return "MovementAllowed";
        case Ev::MovementUnverifiable: return "MovementUnverifiable";
        case Ev::TamperA:              return "TamperA";
        case Ev::TamperB:              return "TamperB";
        case Ev::BatteryLow:           return "BatteryLow";
        case Ev::BatteryReserve:       return "BatteryReserve";
        case Ev::BatteryRecovered:     return "BatteryRecovered";
        case Ev::OtaFinished:          return "OtaFinished(Error)";
        case Ev::CheckLimit:           return "Timer CheckLimit";
        case Ev::TripRecheck:          return "Timer TripRecheck";
        case Ev::Autosleep:            return "Timer Autosleep";
        case Ev::ParkingFix:           return "Timer ParkingFix";
        case Ev::Heartbeat:            return "Timer Heartbeat";
        case Ev::Gnss:                 return "Timer Gnss";
        case Ev::IncidentTx:           return "Timer IncidentTx";
        case Ev::Still:                return "Timer Still";
        case Ev::MovementConfirm:      return "Timer MovementConfirm";
        case Ev::OtaTimeout:           return "Timer OtaTimeout";
        case Ev::CmdStolen:            return "CmdStolen";
        case Ev::CmdCloseIncident:     return "CmdCloseIncident";
        case Ev::CmdSetConfig:         return "CmdSetConfig";
        case Ev::CmdOta:               return "CmdOta";
        case Ev::CmdPing:              return "CmdPing";
        case Ev::ExternalPowerConnected:    return "ExternalPowerConnected";
        case Ev::ExternalPowerDisconnected: return "ExternalPowerDisconnected";
        case Ev::FaultRecorded:        return "FaultRecorded";
        case Ev::FaultReport:          return "Timer FaultReport";
    }
    return "?";
}

// One cell.
struct Cell {
    enum Kind { Ign, Same, To, Depleted } kind;
    State    state = State::Setup;
    Movement movement = Movement::Stopped;
};
inline constexpr Cell I{Cell::Ign};       // Ign: counter, nothing changes.
inline constexpr Cell Q{Cell::Same};      // "=": handled, the pair stays.
inline constexpr Cell D{Cell::Depleted};  // -> Depleted, the pair stays.
constexpr Cell to(State s, Movement m) { return Cell{Cell::To, s, m}; }

inline constexpr Movement Mv = Movement::Moving;
inline constexpr Movement St = Movement::Stopped;
inline constexpr Movement S1 = Movement::Stopped1Min;
inline constexpr State Gu = State::Guard;
inline constexpr State Ch = State::Check;
inline constexpr State Tr = State::Trip;
inline constexpr State In = State::Incident;
inline constexpr State Sv = State::Service;

struct Row {
    Ev   event;
    Cell cells[kCols];
};

// Columns: Setup, Guard, Check/Moving, Check/Stopped, Trip/Moving,
// Trip/Stopped, Incident/Moving, Incident/Stopped, Incident/Stopped1Min,
// Service. Notes of spec 5.2, section 7.4 in brackets.
inline constexpr Row kMatrix[] = {
    // 7.1 Events
    {Ev::BindingComplete,      {to(Gu,St), I, I, I, I, I, I, I, I, I}},                                     // (1)
    {Ev::MotionStarted,        {I, to(Ch,Mv), I, to(Ch,Mv), I, to(Ch,Mv), I, to(In,Mv), to(In,Mv), to(Ch,Mv)}}, // (2-6)
    {Ev::MotionStopped,        {I, I, to(Ch,St), I, to(Tr,St), I, to(In,St), I, I, I}},                      // (3, 7, 8)
    // Incident: no search runs in these starting positions, so the result is stale.
    {Ev::MovementAllowed,      {I, I, to(Tr,Mv), to(Tr,St), I, I, I, I, I, I}},                              // (9)
    {Ev::MovementUnverifiable, {I, I, to(In,Mv), to(In,St), I, I, I, I, I, I}},                              // (11)
    {Ev::TamperA,              {I, to(In,St), to(In,Mv), to(In,St), to(In,Mv), to(In,St), Q, Q, Q, to(In,St)}}, // (12, 13, 6)
    {Ev::TamperB,              {I, to(In,St), to(In,Mv), to(In,St), to(In,Mv), to(In,St), Q, Q, Q, to(In,St)}},
    {Ev::BatteryLow,           {I, I, I, I, I, I, I, I, I, I}},                                              // (15)
    {Ev::BatteryReserve,       {D, D, D, D, D, D, D, D, D, D}},                                              // (16)
    {Ev::BatteryRecovered,     {I, I, I, I, I, I, I, I, I, I}},                                              // (17)
    {Ev::OtaFinished,          {I, I, I, I, I, I, I, I, I, to(Gu,St)}},                                      // (18)

    // 7.2 Timers
    {Ev::CheckLimit,           {I, I, to(In,Mv), to(In,St), I, I, I, I, I, I}},                              // (19)
    {Ev::TripRecheck,          {I, I, I, I, to(Ch,Mv), I, I, I, I, I}},                                      // (20)
    {Ev::Autosleep,            {I, I, I, I, I, to(Gu,St), I, I, I, I}},                                      // (21)
    {Ev::ParkingFix,           {I, I, I, I, I, I, I, I, I, I}},                                              // (22) not armed here
    {Ev::Heartbeat,            {I, Q, Q, Q, Q, Q, Q, Q, Q, Q}},                                              // (23)
    // Gnss runs on the move only; a stopped incident takes its point with
    // step 0 of IncidentTx (decision 16.10).
    {Ev::Gnss,                 {I, I, I, I, I, I, Q, I, I, I}},                                              // (24)
    {Ev::IncidentTx,           {I, I, I, I, I, I, Q, Q, Q, I}},                                              // (24)
    {Ev::Still,                {I, I, I, I, I, I, I, to(In,S1), I, I}},                                      // (8)
    {Ev::MovementConfirm,      {I, I, I, I, I, I, I, I, I, I}},                                              // (32) not armed here
    {Ev::OtaTimeout,           {I, I, I, I, I, I, I, I, I, to(Gu,St)}},                                      // (33)

    // 7.3 Commands
    {Ev::CmdStolen,            {I, to(In,St), to(In,Mv), to(In,St), to(In,Mv), to(In,St), Q, Q, Q, to(In,St)}}, // (25, 26, 6)
    {Ev::CmdCloseIncident,     {I, Q, Q, Q, Q, Q, to(Ch,Mv), to(Gu,St), to(Gu,St), Q}},                      // (27, 28)
    {Ev::CmdSetConfig,         {I, Q, Q, Q, Q, Q, Q, Q, Q, Q}},                                              // (29)
    {Ev::CmdOta,               {I, to(Sv,St), Q, Q, Q, Q, Q, Q, Q, Q}},                                      // (30)
    {Ev::CmdPing,              {I, Q, Q, Q, Q, Q, Q, Q, Q, Q}},

    // External power: only wakes the loop; Ign everywhere (decision H1).
    {Ev::ExternalPowerConnected,    {I, I, I, I, I, I, I, I, I, I}},
    {Ev::ExternalPowerDisconnected, {I, I, I, I, I, I, I, I, I, I}},

    // Fault report (spec change Ch3 10.3). FaultRecorded is handled in every
    // column: it arms the report, and in Setup the rows wait for the binding
    // HELLO -- handled, not Ign. FaultReport is not armed in any starting
    // position (no fault yet), so its notice is stale: Ign.
    {Ev::FaultRecorded,        {Q, Q, Q, Q, Q, Q, Q, Q, Q, Q}},                                              // Ch3 10.3 (1), 10.6
    {Ev::FaultReport,          {I, I, I, I, I, I, I, I, I, I}},                                              // Ch3 10.3 (2) not armed here
};

// 7.0 + note 17: BatteryRecovered leaves Depleted through the restore table.
struct RecoveredExpect { Col col; State s; Movement m; };
inline constexpr RecoveredExpect kRecovered[] = {
    {Col::Setup,          State::Setup,    St},
    {Col::Guard,          State::Guard,    St},
    {Col::CheckMoving,    State::Guard,    St},
    {Col::CheckStopped,   State::Guard,    St},
    {Col::TripMoving,     State::Guard,    St},
    {Col::TripStopped,    State::Guard,    St},
    {Col::IncMoving,      State::Incident, St},
    {Col::IncStopped,     State::Incident, St},
    {Col::IncStopped1Min, State::Incident, S1},
    {Col::Service,        State::Guard,    St},
};

} // namespace ubisum::sibylla
