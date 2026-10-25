#pragma once
#include "core/Event.h"
#include "core/IMotionSensor.h"
#include "core/Services.h"
#include "core/Snapshot.h"
#include "core/Types.h"
#include "core/loop/IMachine.h"
#include <cstdint>
#include <optional>

namespace ubisum {

class Ctx;
struct Plan;

// The machine's position: the three axes and the reasons (spec 5.2, section 4).
// Cells read it but cannot change it directly: a transition goes through
// Ctx::go() and friends, which also record the exit and entry actions.
struct Position {
    State        state         = State::Setup;
    Movement     movement      = Movement::Stopped;
    PowerMode    powerMode     = PowerMode::Normal;
    StateReasons reasons       = StateReasons::of(StateReason::Unbound);
    StateReason  primaryReason = StateReason::Unbound;
};

// Everything else the machine remembers between events (spec 5.2, 4.4).
// Cells may change these fields through Ctx::st().
struct MachineFields {
    // In the NVS snapshot.
    IncidentId    incidentId        = 0;
    IncidentId    lastIncidentId    = 0;
    bool          movementConfirmed = false;
    uint8_t       incidentTxStep    = 0;
    DepletedCause depletedCause     = DepletedCause::None;
    CmdSeq        lastCmdSeq        = 0;

    // RAM only. No "HEARTBEAT postponed" flag: postponed means the Heartbeat
    // timer is not armed (table document, draft 3, section 9).
    KeyKind       keyKind           = KeyKind::None;  // A trip does not survive a reset.
    KeyId         keyId             = 0;

    // IRetainedStore: survives deep sleep, lost on a reset.
    uint64_t      stateEnteredUs        = 0;
    uint64_t      lastKeyConfirmedUs    = 0;
    bool          lastKeyConfirmedValid = false;

    // Current movement by the monotonic clock of this run; invalid after a
    // reset and after deep sleep.
    uint64_t      motionStartedUs   = 0;
    uint64_t      motionStoppedUs   = 0;
    bool          motionStartValid  = false;

    // Operations in progress. authOp is 0 when no key search runs.
    AuthOp        authOp            = 0;
    AuthOp        authCounter       = 0;
    bool          otaActive         = false;
    // No copy of the timers: the timer table is the only source of truth (F3).
};

// The tracker state machine (state machine spec, draft 5.2 and part II).
//
// Called only by the event loop, from one thread. Every service it calls
// returns at once; results of long operations come back as events. The cell
// of the table for the position and the event (src/handlers/CellTable.cpp)
// decides "what and where to"; the side effects are recorded in a transition
// plan and executed by commit() in the order of spec 5.2, section 9.4.
//
// The event loop sees it only through IMachine (core/loop/IMachine.h): events
// in, the three axes out, and the insurance write before sleep.
class StateMachine : public IMachine {
public:
    // Only remembers the references (HLD section 19.1); the work is in start().
    explicit StateMachine(const Services& services);

    StateMachine(const StateMachine&) = delete;
    StateMachine& operator=(const StateMachine&) = delete;

    // Restores the position once per wake-up, before the first handle():
    // after deep sleep the snapshot as it is, with the timer table and the
    // retained data; after a reset the restore table of spec 5.2, section 8.
    void start(const StartInfo& info, const std::optional<MachineSnapshot>& stored);

    // --- IMachine: the event loop's view (event loop spec 6.3) ---

    // Handles one event to the end (run-to-completion).
    void handle(const Event& e) override;

    // The snapshot for the safety write of the wake cycle (HLD section 4, step 8).
    MachineSnapshot snapshot() const;

    State     state() const override { return pos_.state; }
    Movement  movement() const override { return pos_.movement; }
    PowerMode powerMode() const override { return pos_.powerMode; }

    // The insurance write before sleep (HLD section 4, step 8; F4, F17): the
    // snapshot is written if it differs from the last one written
    // successfully -- after a failed write in a transition, for example.
    // Nothing is written when it is unchanged: flash wears.
    void persistIfChanged() override;

    // --- Beyond the loop's view ---

    StateReasons reasons() const { return pos_.reasons; }

    // The command processor drops a repeated command number before the machine.
    CmdSeq lastCmdSeq() const { return f_.lastCmdSeq; }

    // Read-only view for tests and diagnostics.
    const Position&      position() const { return pos_; }
    const MachineFields& fields() const { return f_; }

private:
    friend class Ctx;

    bool isStaleAuthResult(const Event& e) const;
    void dispatch(Ctx& ctx, const Event& e);
    void commit(Plan& plan);
    void persistSnapshotIfChanged();
    RetainedState retained() const;

    const Services&                services_;
    Position                       pos_;
    MachineFields                  f_;
    std::optional<MachineSnapshot> persisted_;      // Last snapshot written.
    std::optional<RetainedState>   savedRetained_;  // Last retained data saved.
    std::optional<SensorSetting>   sensorApplied_;  // Last sensor mode set.
};

// Sensor mode and profile as a function of the axes (spec 5.2, section 4.1).
SensorSetting sensorFor(State s, Movement m, PowerMode p);

} // namespace ubisum
