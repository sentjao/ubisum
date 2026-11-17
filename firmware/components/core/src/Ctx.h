#pragma once
#include "Plan.h"
#include "core/Event.h"
#include "core/StateMachine.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// How a state is entered.
enum class Entry : uint8_t {
    Normal,   // An ordinary transition.
    Restore,  // The restore table: after a reset or on leaving Depleted.
};

// What a cell may do (state machine spec, part II, section 18.4; table
// document, draft 3): read the position, read and change the other fields, ask queries (clock,
// configuration, policy) and record side effects into the plan. It can
// neither call a service with side effects directly nor change the position
// past go() and friends, so it cannot break the order of section 9.4 or skip
// the exit and entry actions.
class Ctx {
public:
    Ctx(StateMachine& machine, Plan& plan, const Event* event);

    Ctx(const Ctx&) = delete;
    Ctx& operator=(const Ctx&) = delete;

    // --- Position and fields (immediate) ---

    const Position&      pos() const { return m_.pos_; }
    MachineFields&       st() { return m_.f_; }
    const MachineFields& st() const { return m_.f_; }
    uint64_t             now() const { return now_; }
    const MachineConfig& config() const;

    bool isMoving() const { return pos().movement == Movement::Moving; }

    // --- Queries (immediate) ---

    std::optional<uint64_t> gnssDelayUs() const;  // Incident on the move.
    std::optional<uint64_t> incidentTxDelayUs(uint8_t step) const;
    uint64_t                heartbeatIntervalUs() const;
    bool                    canUpdate() const;
    bool                    isOutboxEmpty() const;
    uint64_t                updateLimitUs(CmdSeq seq) const;
    bool                    applyTrial(CmdSeq seq);  // Repeat is harmless.

    // Seconds since a key last answered; kKeySeenUnknown if not known.
    uint32_t keySeenAgoS() const;

    // The fault record (spec change Ch3 10.4): anything to report at all, and
    // a protection-degrading fault no report has carried yet.
    bool hasOutstandingFaults() const;
    bool hasNewDegradingFaults() const;

    // A message with the current axes, reasons and incident filled in.
    OutboxItem item(MessageType type) const;

    // --- Position changes (step 2, in RAM) ---

    // Changes the state. Exit actions of the old state and entry actions of
    // the new one (spec 5.2, section 9.3) are recorded here, in one place;
    // cells do not repeat them. For Incident, confirmedIfStopped is
    // movementConfirmed when it is entered stopped (note 19). Only for a
    // change of STATE: into the same state it is refused as a program error
    // (a StateMachineError fault row) -- a change of movement is setMovement().
    void go(State to, Movement movement, StateReasons reasons, StateReason primary,
            bool confirmedIfStopped = false);
    void go(State to, Movement movement, StateReason reason) {
        go(to, movement, StateReasons::of(reason), reason);
    }

    // The restore table: puts the machine into a state without exit actions
    // and without a new incident number.
    void restoreInto(State to, Movement movement, StateReasons reasons, StateReason primary);

    // Changes the movement within the state; the sensor follows (commit()).
    void setMovement(Movement movement);

    void addReason(StateReason r);

    // Normal / Depleted. Not a change of state: no exit or entry actions.
    void setPowerMode(PowerMode mode);

    // A new incident's number: the number of its INCIDENT_START item, taken
    // now, before any other number of the transition.
    IncidentId takeIncidentNumber();

    // A new command number: written in the same snapshot (finding N5).
    void acceptCommand(CmdSeq seq) { m_.f_.lastCmdSeq = seq; }

    // --- Side effects (recorded; executed by commit()) ---

    // New AuthOp, requestCheck, CheckLimit.
    void startKeySearch();
    // Cancels the search, if any, and CheckLimit.
    void stopKeySearch();

    void arm(TimerType type, uint64_t delayUs);
    void cancel(TimerType type);
    void cancelAllTimers();
    // Armed after this plan, as far as the cell can tell.
    bool isArmed(TimerType type) const;

    void enqueue(const OutboxItem& item);
    void ack(CmdSeq seq);
    void nack(CmdSeq seq, NackReason reason);
    void nack(CmdSeq seq, const CommandRefusal& refusal);
    void retireLoops() { p_.retireLoops = true; }
    void captureParkingPoint() { p_.captureParkingPoint = true; }
    void requestTrackPoint() { p_.requestTrackPoint = true; }
    void cancelPositioning() { p_.cancelPositioning = true; }
    void startUpdate(CmdSeq seq);
    void abortUpdate();
    void session() { p_.session = true; }
    void reboot() { p_.reboot = true; }

    // --- Diagnostics (immediate) ---

    // An Ign cell: counter and a debug line with the event and the position.
    void ignore();
    void count(Counter c);
    // A fault row: the machine broke its own invariant.
    void recordMachineError(StateMachineErrorKind kind);
    // A fault row: a caller gave the machine what their contract excludes.
    void recordContractViolation(ContractViolationKind kind);
    void logInfo(const char* what);
    void logError(const char* what);

private:
    void exitActions(State from);
    void enterActions(State to, State from, Entry entry, bool confirmedIfStopped);
    void armHeartbeatOnEntry(State to, State from, Entry entry);
    void armHeartbeatAfterHello();
    void armFaultReportOnEntry(State to, State from, Entry entry);
    void refuseSameStateTransition(Movement movement);
    void overflow();

    StateMachine& m_;
    Plan&         p_;
    const Event*  event_;
    uint64_t      now_;
};

} // namespace ubisum
