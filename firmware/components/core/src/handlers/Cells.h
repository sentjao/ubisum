#pragma once
#include "../Ctx.h"
#include "core/Event.h"

// The cells of the machine (table document, draft 3, section 3; spec 5.2,
// section 7). A cell is a plain function: it gets the whole context and the
// event, decides by the data (plain if) and records the reaction. Which cell
// runs is decided by the table in CellTable.cpp, never inside a cell.
//
// One function serves every cell with the same behaviour. Files are by state;
// cells used by several states are in CommonCells.cpp. "Note n" refers to
// spec 5.2, section 7.4.

namespace ubisum::handlers {

using Cell = void (*)(Ctx&, const Event&);

// --- Common (CommonCells.cpp) ---

void ignore(Ctx& c, const Event& e);                  // Ign: counter and a debug line.
void tamperA(Ctx& c, const Event& e);                 // Note 13.
void tamperB(Ctx& c, const Event& e);
void batteryReserve(Ctx& c, const Event& e);          // Note 16: freeze in Depleted.
void stolen(Ctx& c, const Event& e);                  // Notes 25, 26.
void ackCommand(Ctx& c, const Event& e);              // Note 27.
void setConfig(Ctx& c, const Event& e);               // Note 29.
void refuseOta(Ctx& c, const Event& e);               // OTA outside Guard.
void refuseCommand(Ctx& c, const Event& e);           // The processor's refusal: its NACK.
void sendHeartbeat(Ctx& c, const Event& e);           // Guard, Incident (draft 3, 9.1).
void deferHeartbeat(Ctx& c, const Event& e);          // Check, Trip, Service: no radio.
void startCheck(Ctx& c, const Event& e);              // Note 2: a start is a check.
void noteFault(Ctx& c, const Event& e);               // Ch3 10.3 rule 1: arm the report.
void keepFaultsForHello(Ctx& c, const Event& e);      // Setup: the binding HELLO takes them.
void sendFaultReport(Ctx& c, const Event& e);         // Guard, Incident (Ch3 10.3 rule 2).
void deferFaultReport(Ctx& c, const Event& e);        // Check, Trip, Service: no radio.

// Not a cell: the position is broken and any cell would be a guess.
void invalidPair(Ctx& c, const Event& e);

// --- Setup (SetupCells.cpp) ---

void bind(Ctx& c, const Event& e);                    // Note 1.

// --- Guard (GuardCells.cpp) ---

void captureParkingPoint(Ctx& c, const Event& e);     // Note 22.
void startUpdate(Ctx& c, const Event& e);             // Note 30.

// --- Check (CheckCells.cpp) ---

void stopCheckMovement(Ctx& c, const Event& e);       // Note 3: the search goes on.
void resumeCheckMovement(Ctx& c, const Event& e);     // Note 3: the same movement goes on.
void checkFoundKey(Ctx& c, const Event& e);           // Note 9.
void checkUnverifiable(Ctx& c, const Event& e);       // Note 11.
void checkLimitReached(Ctx& c, const Event& e);       // Note 19.

// --- Trip (TripCells.cpp) ---

void stopTripMovement(Ctx& c, const Event& e);        // Note 7.
void recheckOnTheMove(Ctx& c, const Event& e);        // Note 20.
void endTrip(Ctx& c, const Event& e);                 // Note 21.

// --- Incident (IncidentCells.cpp) ---

void incidentMotionStarted(Ctx& c, const Event& e);   // Note 5.
void incidentMotionStopped(Ctx& c, const Event& e);   // Note 8.
void markStillOneMinute(Ctx& c, const Event& e);      // Note 8.
void confirmMovement(Ctx& c, const Event& e);         // Note 32.
void incidentSearchEnded(Ctx& c, const Event& e);     // Note 10.
void incidentTrackPoint(Ctx& c, const Event& e);      // Note 24.
void incidentTransmit(Ctx& c, const Event& e);        // Note 24.
void closeIncidentByKey(Ctx& c, const Event& e);      // Note 10.
void closeIncidentOnCommand(Ctx& c, const Event& e);  // The number, then Stolen, then close.
void closeStolenIncident(Ctx& c, const Event& e);     // The number, then close.

// --- Service (ServiceCells.cpp) ---

void updateFinished(Ctx& c, const Event& e);          // Note 18.
void updateTimedOut(Ctx& c, const Event& e);          // Note 33.

// --- Depleted (DepletedCells.cpp) ---

void recoverCharge(Ctx& c, const Event& e);           // Note 17.
void refuseCommandDepleted(Ctx& c, const Event& e);   // Finding N6.

} // namespace ubisum::handlers
