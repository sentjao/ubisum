#pragma once
#include "Ctx.h"
#include "core/Event.h"
#include "core/Snapshot.h"
#include "core/Types.h"

// Behaviour shared by several cells (state machine spec, part II, 18.5).
// Free functions that cells (handlers/*Cells.cpp) call explicitly; there is
// no inheritance of behaviour. "Note n" refers to spec 5.2, section 7.4.

namespace ubisum {

// --- Any state ---

// TAMPER: a repeat of the same antenna is ignored; otherwise the reason is
// added or an incident starts, TAMPER and a session at once (note 13).
void onTamper(Ctx& c, Antenna antenna);

// STOLEN: Stolen into the reasons or a new incident; key search stops (note 26).
void onStolen(Ctx& c, CmdSeq seq);

// Charge below the reserve: freeze in Depleted (note 16).
void onBatteryReserve(Ctx& c);

// --- Commands without a state of their own ---

void ackWithoutAction(Ctx& c, CmdSeq seq);  // Note 27.
void onSetConfig(Ctx& c, CmdSeq seq);       // Note 29.

// An update needs time and must end before the Service awake limit.
bool isValidUpdateLimit(uint64_t limitUs);
// OTA outside Guard: never started; a bad limit is named, else Busy.
void refuseUpdate(Ctx& c, CmdSeq seq);

// --- Movement ---

// A new movement starts now (note 2).
void markMotionStart(Ctx& c);

// Check or Trip: the movement of the source when an incident starts there.
Movement sourceMovement(const Ctx& c);

// --- Check ---

// Check ended without a key: CheckLimit (NoKey) or MovementUnverifiable.
// Stopped: short movement closes at once, otherwise a confirmed stopped
// incident; moving: an incident on the move (notes 11, 19).
void checkEndedWithoutKey(Ctx& c, StateReason reason);

// A key answered in Check (note 9).
void checkFoundKey(Ctx& c, const AuthResult& a);

// --- Incident ---

void enterIncident(Ctx& c, StateReasons reasons, StateReason primary, Movement m,
                   bool confirmedIfStopped = false);

// Re-arms Gnss and IncidentTx by the comm policy for the current movement.
// Stopped: no Gnss; the one point goes with the first step of the ladder.
void rearmIncidentTimers(Ctx& c);

// Incident stopped and the bike starts moving (note 5).
void incidentMotionStarted(Ctx& c);

// Incident moving and the bike stops: short movement or stopped (note 8).
void incidentMotionStopped(Ctx& c);

// Gnss and IncidentTx fired (note 24). Gnss runs on the move only; a stopped
// incident takes one point at step 0 of the ladder and then sends the same
// position (decision 16.10).
void incidentGnss(Ctx& c);
void incidentTx(Ctx& c);

// Key search in an incident gave up: limit or "cannot check" (note 10).
void incidentSearchEnded(Ctx& c);

// Closing an incident (spec 5.2, section 4.3).
void closeIncidentByKey(Ctx& c, const AuthResult& a);   // (a), note 10.
void closeIncidentByOwner(Ctx& c, CmdSeq seq);          // (c), note 28.

// --- Restore (spec 5.2, section 8; part II, 18.6) ---

// The restore table from the row "not bound", then HELLO -- after a power-on
// or a reset, and after leaving Depleted (note 17). The same table; HELLO
// differs: only a reset has a reset reason.
void restoreAfterReset(Ctx& c, ResetReason resetReason);
void restoreAfterDepleted(Ctx& c);

} // namespace ubisum
