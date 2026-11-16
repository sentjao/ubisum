#pragma once
// The Sibyl's books: the matrix of the state machine spec, copied BY HAND,
// cell by cell, from the spec -- never from the code of the cells: otherwise
// an error of a cell would get into the expectations as well.
//
// The copy is literal. A cell says what the spec's cell says, including both
// outcomes of a two-way cell ("stops, or Guard if the movement was short"),
// and nothing about how a test reaches it. Bringing an event to its cell --
// arming the timer, starting a key search, putting rows into the fault
// record -- is the job of each pass. The spec's note numbers are left out.
//
// One copy, read by two passes: the machine alone (unittests/test_matrix.cpp)
// and the machine inside the real event loop (integrationtests/
// test_assembly.cpp).

#include "core/Event.h"
#include "core/ICommandReply.h"
#include "core/Types.h"

#include <cstdint>
#include <optional>

namespace ubisum::sibylla {

// The columns: the ten allowed (State, Movement) pairs, and Depleted -- one
// column for any pair.
enum class Col { Setup, Guard, CheckMoving, CheckStopped, TripMoving, TripStopped,
                 IncMoving, IncStopped, IncStopped1Min, Service, Depleted };
inline constexpr int kCols = 11;
inline constexpr int kPairCols = 10;   // The columns before Depleted.

inline const char* colName(Col c)
{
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
        case Col::Depleted:       return "Depleted";
    }
    return "?";
}

// The rows: every event type, with Timer split by TimerType.
enum class Ev {
    BindingComplete, MotionStarted, MotionStopped, MovementAllowed, MovementUnverifiable,
    TamperA, TamperB, BatteryReserve, BatteryRecovered, OtaFinished,
    CheckLimit, TripRecheck, Autosleep, ParkingFix, Heartbeat, Gnss, IncidentTx, Still,
    MovementConfirm, OtaTimeout,
    CmdStolen, CmdCloseIncident, CmdSetConfig, CmdOta, CmdCloseStolen, CmdRefused,
    ExternalPowerConnected, ExternalPowerDisconnected,
    FaultRecorded, FaultReport,
};
inline constexpr int kEvCount = static_cast<int>(Ev::FaultReport) + 1;

inline const char* evName(Ev e)
{
    switch (e) {
        case Ev::BindingComplete:           return "BindingComplete";
        case Ev::MotionStarted:             return "MotionStarted";
        case Ev::MotionStopped:             return "MotionStopped";
        case Ev::MovementAllowed:           return "MovementAllowed";
        case Ev::MovementUnverifiable:      return "MovementUnverifiable";
        case Ev::TamperA:                   return "TamperA";
        case Ev::TamperB:                   return "TamperB";
        case Ev::BatteryReserve:            return "BatteryReserve";
        case Ev::BatteryRecovered:          return "BatteryRecovered";
        case Ev::OtaFinished:               return "OtaFinished";
        case Ev::CheckLimit:                return "Timer CheckLimit";
        case Ev::TripRecheck:               return "Timer TripRecheck";
        case Ev::Autosleep:                 return "Timer Autosleep";
        case Ev::ParkingFix:                return "Timer ParkingFix";
        case Ev::Heartbeat:                 return "Timer Heartbeat";
        case Ev::Gnss:                      return "Timer Gnss";
        case Ev::IncidentTx:                return "Timer IncidentTx";
        case Ev::Still:                     return "Timer Still";
        case Ev::MovementConfirm:           return "Timer MovementConfirm";
        case Ev::OtaTimeout:                return "Timer OtaTimeout";
        case Ev::CmdStolen:                 return "CmdStolen";
        case Ev::CmdCloseIncident:          return "CmdCloseIncident";
        case Ev::CmdSetConfig:              return "CmdSetConfig";
        case Ev::CmdOta:                    return "CmdOta";
        case Ev::CmdCloseStolen:            return "CmdCloseStolen";
        case Ev::CmdRefused:                return "CmdRefused";
        case Ev::ExternalPowerConnected:    return "ExternalPowerConnected";
        case Ev::ExternalPowerDisconnected: return "ExternalPowerDisconnected";
        case Ev::FaultRecorded:             return "FaultRecorded";
        case Ev::FaultReport:               return "Timer FaultReport";
    }
    return "?";
}

// The timer of a timer row; nothing for the other rows.
inline std::optional<TimerType> timerOf(Ev e)
{
    switch (e) {
        case Ev::CheckLimit:                return TimerType::CheckLimit;
        case Ev::TripRecheck:               return TimerType::TripRecheck;
        case Ev::Autosleep:                 return TimerType::Autosleep;
        case Ev::ParkingFix:                return TimerType::ParkingFix;
        case Ev::Heartbeat:                 return TimerType::Heartbeat;
        case Ev::Gnss:                      return TimerType::Gnss;
        case Ev::IncidentTx:                return TimerType::IncidentTx;
        case Ev::Still:                     return TimerType::Still;
        case Ev::MovementConfirm:           return TimerType::MovementConfirm;
        case Ev::OtaTimeout:                return TimerType::OtaTimeout;
        case Ev::FaultReport:               return TimerType::FaultReport;
        case Ev::BindingComplete:
        case Ev::MotionStarted:
        case Ev::MotionStopped:
        case Ev::MovementAllowed:
        case Ev::MovementUnverifiable:
        case Ev::TamperA:
        case Ev::TamperB:
        case Ev::BatteryReserve:
        case Ev::BatteryRecovered:
        case Ev::OtaFinished:
        case Ev::CmdStolen:
        case Ev::CmdCloseIncident:
        case Ev::CmdSetConfig:
        case Ev::CmdOta:
        case Ev::CmdCloseStolen:
        case Ev::CmdRefused:
        case Ev::ExternalPowerConnected:
        case Ev::ExternalPowerDisconnected:
        case Ev::FaultRecorded:             return std::nullopt;
    }
    return std::nullopt;
}

// The row of a timer.
inline Ev rowOf(TimerType t)
{
    for (int i = 0; i < kEvCount; ++i)
    {
        const Ev e = static_cast<Ev>(i);
        if (timerOf(e) == t)
            return e;
    }
    return Ev::FaultReport;
}

// One outcome of a cell, in the words of the spec's matrix.
struct Outcome {
    enum Kind : uint8_t {
        None,         // No second outcome.
        Ign,          // "Ign": a counter and a log line, nothing else.
        Same,         // "=": handled, the position stays.
        Go,           // "-> X": a transition, with exit and entry actions.
        Move,         // "=> moving": only the movement changes, within the state.
        ToDepleted,   // "-> Depleted": only the power mode changes.
        Restore,      // "restore": back to Normal through the restore table.
        Violation,    // "violation": a command reached the machine in Depleted -- a fault row, nothing else.
        Reboot,       // "reboot".
    };
    // What a "=" cell says it does.
    enum Say : uint8_t { Nothing, Send, Postpone, Ack, Nack };

    Kind     kind = None;
    State    state = State::Setup;
    Movement movement = Movement::Stopped;
    Say      say = Nothing;
    uint8_t  nackReasons = 0;   // Nack: the reasons it may give, one bit each.
};

constexpr uint8_t reasonBit(NackReason r) { return static_cast<uint8_t>(1u << static_cast<unsigned>(r)); }

// One cell: one outcome, or two ("A or B") -- which one depends on what the
// cell reads (the length of the movement, the limit of an update, its result).
struct Cell {
    Outcome first;
    Outcome second;

    constexpr Cell(Outcome o) : first(o), second() {}
    constexpr Cell(Outcome a, Outcome b) : first(a), second(b) {}
    constexpr bool isTwoWay() const { return second.kind != Outcome::None; }
};

inline constexpr Outcome Ign{Outcome::Ign};
inline constexpr Outcome Eq{Outcome::Same};
inline constexpr Outcome Send{Outcome::Same, State::Setup, Movement::Stopped, Outcome::Send};
inline constexpr Outcome Postpone{Outcome::Same, State::Setup, Movement::Stopped, Outcome::Postpone};
inline constexpr Outcome Ack{Outcome::Same, State::Setup, Movement::Stopped, Outcome::Ack};
// NACK with its reason. Busy: an update command outside Guard. In Guard the
// command's limit and the battery decide: too long a limit or too little
// charge.
inline constexpr Outcome NackBusy{Outcome::Same, State::Setup, Movement::Stopped, Outcome::Nack,
                                  reasonBit(NackReason::Busy)};
inline constexpr Outcome NackLimitOrBattery{Outcome::Same, State::Setup, Movement::Stopped, Outcome::Nack,
                                            static_cast<uint8_t>(reasonBit(NackReason::InvalidLimit) |
                                                                 reasonBit(NackReason::LowBattery))};
// The processor's NACK for a command it refused: unknown, or invalid.
inline constexpr Outcome NackRefused{Outcome::Same, State::Setup, Movement::Stopped, Outcome::Nack,
                                     static_cast<uint8_t>(reasonBit(NackReason::UnknownCommand) |
                                                          reasonBit(NackReason::InvalidCommand))};
inline constexpr Outcome Depl{Outcome::ToDepleted};
inline constexpr Outcome Restore{Outcome::Restore};
inline constexpr Outcome Violation{Outcome::Violation};
inline constexpr Outcome Reboot{Outcome::Reboot};
constexpr Outcome go(State s, Movement m) { return Outcome{Outcome::Go, s, m}; }
constexpr Outcome move(Movement m) { return Outcome{Outcome::Move, State::Setup, m}; }
constexpr Cell either(Outcome a, Outcome b) { return Cell{a, b}; }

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

// In the order of the spec: events, timers, commands. Columns: Setup, Guard,
// Check/Moving, Check/Stopped, Trip/Moving, Trip/Stopped, Incident/Moving,
// Incident/Stopped, Incident/Stopped1Min, Service, Depleted.
inline constexpr Row kMatrix[] = {
    // Events
    {Ev::BindingComplete,      {go(Gu,St), Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign}},
    {Ev::MotionStarted,        {Ign, go(Ch,Mv), Ign, move(Mv), Ign, go(Ch,Mv), Ign, move(Mv), move(Mv), go(Ch,Mv),
                                Ign}},
    {Ev::MotionStopped,        {Ign, Ign, move(St), Ign, move(St), Ign, either(move(St), go(Gu,St)), Ign, Ign, Ign,
                                Ign}},
    {Ev::MovementAllowed,      {Ign, Ign, go(Tr,Mv), go(Tr,St), Ign, Ign, go(Tr,Mv), go(Tr,St), go(Tr,St), Ign, Ign}},
    {Ev::MovementUnverifiable, {Ign, Ign, go(In,Mv), either(go(In,St), go(Gu,St)), Ign, Ign, Eq, Eq, Eq, Ign, Ign}},
    {Ev::TamperA,              {Ign, go(In,St), go(In,Mv), go(In,St), go(In,Mv), go(In,St), Eq, Eq, Eq, go(In,St),
                                Ign}},
    {Ev::TamperB,              {Ign, go(In,St), go(In,Mv), go(In,St), go(In,Mv), go(In,St), Eq, Eq, Eq, go(In,St),
                                Ign}},
    {Ev::BatteryReserve,       {Depl, Depl, Depl, Depl, Depl, Depl, Depl, Depl, Depl, Depl, Ign}},
    {Ev::BatteryRecovered,     {Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Restore}},
    {Ev::OtaFinished,          {Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, either(Reboot, go(Gu,St)), Ign}},
    {Ev::ExternalPowerConnected,    {Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign}},
    {Ev::ExternalPowerDisconnected, {Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign}},
    {Ev::FaultRecorded,        {Eq, Eq, Eq, Eq, Eq, Eq, Eq, Eq, Eq, Eq, Ign}},

    // Timers
    {Ev::CheckLimit,           {Ign, Ign, go(In,Mv), either(go(In,St), go(Gu,St)), Ign, Ign, Eq, Eq, Eq, Ign, Ign}},
    {Ev::TripRecheck,          {Ign, Ign, Ign, Ign, go(Ch,Mv), Ign, Ign, Ign, Ign, Ign, Ign}},
    {Ev::Autosleep,            {Ign, Ign, Ign, Ign, Ign, go(Gu,St), Ign, Ign, Ign, Ign, Ign}},
    {Ev::ParkingFix,           {Ign, Eq, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign}},
    {Ev::Heartbeat,            {Ign, Send, Postpone, Postpone, Postpone, Postpone, Send, Send, Send, Postpone, Ign}},
    {Ev::Gnss,                 {Ign, Ign, Ign, Ign, Ign, Ign, Eq, Ign, Ign, Ign, Ign}},
    {Ev::IncidentTx,           {Ign, Ign, Ign, Ign, Ign, Ign, Eq, Eq, Eq, Ign, Ign}},
    {Ev::Still,                {Ign, Ign, Ign, Ign, Ign, Ign, Ign, move(S1), Ign, Ign, Ign}},
    {Ev::MovementConfirm,      {Ign, Ign, Ign, Ign, Ign, Ign, Eq, Ign, Ign, Ign, Ign}},
    {Ev::OtaTimeout,           {Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, Ign, go(Gu,St), Ign}},
    {Ev::FaultReport,          {Ign, Send, Postpone, Postpone, Postpone, Postpone, Send, Send, Send, Postpone, Ign}},

    // Commands
    {Ev::CmdStolen,            {Ign, go(In,St), go(In,Mv), go(In,St), go(In,Mv), go(In,St), Eq, Eq, Eq, go(In,St),
                                Violation}},
    {Ev::CmdCloseIncident,     {Ign, Ack, Ack, Ack, Ack, Ack, go(Ch,Mv), go(Gu,St), go(Gu,St), Ack, Violation}},
    {Ev::CmdSetConfig,         {Ign, Eq, Eq, Eq, Eq, Eq, Eq, Eq, Eq, Eq, Violation}},
    {Ev::CmdOta,               {Ign, either(go(Sv,St), NackLimitOrBattery), NackBusy, NackBusy, NackBusy,
                                NackBusy, NackBusy, NackBusy, NackBusy, NackBusy, Violation}},
    {Ev::CmdCloseStolen,       {Ign, Ack, Ack, Ack, Ack, Ack, go(Ch,Mv), go(Gu,St), go(Gu,St), Ack, Violation}},
    {Ev::CmdRefused,           {Ign, NackRefused, NackRefused, NackRefused, NackRefused, NackRefused, NackRefused,
                                NackRefused, NackRefused, NackRefused, Violation}},
};

// The restore table: where BatteryRecovered leads out of Depleted, by the
// pair the device was frozen in.
struct RestoreExpect {
    Col      col;
    State    state;
    Movement movement;
};
inline constexpr RestoreExpect kRestore[] = {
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
