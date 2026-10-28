#include "CellTable.h"
#include "../TableCheck.h"

// The cell table (table document, draft 3, section 3): what every event does
// in every position. One block per event (a row of the matrix of spec 5.2,
// section 7), one line per column, in the order of Column. A missing row, a
// row given twice or a missing cell does not compile (TableCheck.h).
//
// A cell either changes the state (go(), with exit and entry actions) or
// changes only the movement within the state (setMovement()) -- never both,
// and never go() into the same state (section 4).

namespace ubisum::handlers {

namespace {

using CellRow = table::Row<EventKey, Cell, kColumnCount>;

constexpr CellRow kRows[] = {
    // BindingComplete -- Note 1; outside Setup Ign (H5).
    {EventKey::BindingComplete, {
        /* Setup               */ bind,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ ignore,
        /* IncidentStopped     */ ignore,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // MotionStarted -- Notes 2-6.
    {EventKey::MotionStarted, {
        /* Setup               */ ignore,
        /* Guard               */ startCheck,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ resumeCheckMovement,
        /* TripMoving          */ ignore,
        /* TripStopped         */ startCheck,
        /* IncidentMoving      */ ignore,
        /* IncidentStopped     */ incidentMotionStarted,
        /* IncidentStopped1Min */ incidentMotionStarted,
        /* Service             */ startCheck,
        /* Depleted            */ ignore,
    }},
    // MotionStopped -- Notes 3, 7, 8.
    {EventKey::MotionStopped, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ stopCheckMovement,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ stopTripMovement,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ incidentMotionStopped,
        /* IncidentStopped     */ ignore,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // MovementAllowed -- Notes 9, 10.
    {EventKey::MovementAllowed, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ checkFoundKey,
        /* CheckStopped        */ checkFoundKey,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ closeIncidentByKey,
        /* IncidentStopped     */ closeIncidentByKey,
        /* IncidentStopped1Min */ closeIncidentByKey,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // MovementUnverifiable -- Notes 10, 11.
    {EventKey::MovementUnverifiable, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ checkUnverifiable,
        /* CheckStopped        */ checkUnverifiable,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ incidentSearchEnded,
        /* IncidentStopped     */ incidentSearchEnded,
        /* IncidentStopped1Min */ incidentSearchEnded,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // TamperA -- Notes 12, 13.
    {EventKey::TamperA, {
        /* Setup               */ ignore,
        /* Guard               */ tamperA,
        /* CheckMoving         */ tamperA,
        /* CheckStopped        */ tamperA,
        /* TripMoving          */ tamperA,
        /* TripStopped         */ tamperA,
        /* IncidentMoving      */ tamperA,
        /* IncidentStopped     */ tamperA,
        /* IncidentStopped1Min */ tamperA,
        /* Service             */ tamperA,
        /* Depleted            */ ignore,
    }},
    // TamperB -- Notes 12, 13.
    {EventKey::TamperB, {
        /* Setup               */ ignore,
        /* Guard               */ tamperB,
        /* CheckMoving         */ tamperB,
        /* CheckStopped        */ tamperB,
        /* TripMoving          */ tamperB,
        /* TripStopped         */ tamperB,
        /* IncidentMoving      */ tamperB,
        /* IncidentStopped     */ tamperB,
        /* IncidentStopped1Min */ tamperB,
        /* Service             */ tamperB,
        /* Depleted            */ ignore,
    }},
    // BatteryReserve -- Note 16.
    {EventKey::BatteryReserve, {
        /* Setup               */ batteryReserve,
        /* Guard               */ batteryReserve,
        /* CheckMoving         */ batteryReserve,
        /* CheckStopped        */ batteryReserve,
        /* TripMoving          */ batteryReserve,
        /* TripStopped         */ batteryReserve,
        /* IncidentMoving      */ batteryReserve,
        /* IncidentStopped     */ batteryReserve,
        /* IncidentStopped1Min */ batteryReserve,
        /* Service             */ batteryReserve,
        /* Depleted            */ ignore,
    }},
    // BatteryRecovered -- Note 17.
    {EventKey::BatteryRecovered, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ ignore,
        /* IncidentStopped     */ ignore,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ ignore,
        /* Depleted            */ recoverCharge,
    }},
    // OtaFinished -- Note 18.
    {EventKey::OtaFinished, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ ignore,
        /* IncidentStopped     */ ignore,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ updateFinished,
        /* Depleted            */ ignore,
    }},
    // CmdStolen -- Notes 25, 26.
    {EventKey::CmdStolen, {
        /* Setup               */ ignore,
        /* Guard               */ stolen,
        /* CheckMoving         */ stolen,
        /* CheckStopped        */ stolen,
        /* TripMoving          */ stolen,
        /* TripStopped         */ stolen,
        /* IncidentMoving      */ stolen,
        /* IncidentStopped     */ stolen,
        /* IncidentStopped1Min */ stolen,
        /* Service             */ stolen,
        /* Depleted            */ refuseCommandDepleted,
    }},
    // CmdCloseIncident -- Notes 27, 28.
    {EventKey::CmdCloseIncident, {
        /* Setup               */ ignore,
        /* Guard               */ ackCommand,
        /* CheckMoving         */ ackCommand,
        /* CheckStopped        */ ackCommand,
        /* TripMoving          */ ackCommand,
        /* TripStopped         */ ackCommand,
        /* IncidentMoving      */ closeIncidentByOwner,
        /* IncidentStopped     */ closeIncidentByOwner,
        /* IncidentStopped1Min */ closeIncidentByOwner,
        /* Service             */ ackCommand,
        /* Depleted            */ refuseCommandDepleted,
    }},
    // CmdSetConfig -- Note 29.
    {EventKey::CmdSetConfig, {
        /* Setup               */ ignore,
        /* Guard               */ setConfig,
        /* CheckMoving         */ setConfig,
        /* CheckStopped        */ setConfig,
        /* TripMoving          */ setConfig,
        /* TripStopped         */ setConfig,
        /* IncidentMoving      */ setConfig,
        /* IncidentStopped     */ setConfig,
        /* IncidentStopped1Min */ setConfig,
        /* Service             */ setConfig,
        /* Depleted            */ refuseCommandDepleted,
    }},
    // CmdOta -- Note 30.
    {EventKey::CmdOta, {
        /* Setup               */ ignore,
        /* Guard               */ startUpdate,
        /* CheckMoving         */ refuseOtaBusy,
        /* CheckStopped        */ refuseOtaBusy,
        /* TripMoving          */ refuseOtaBusy,
        /* TripStopped         */ refuseOtaBusy,
        /* IncidentMoving      */ refuseOtaBusy,
        /* IncidentStopped     */ refuseOtaBusy,
        /* IncidentStopped1Min */ refuseOtaBusy,
        /* Service             */ refuseOtaBusy,
        /* Depleted            */ refuseCommandDepleted,
    }},
    // CmdPing.
    {EventKey::CmdPing, {
        /* Setup               */ ignore,
        /* Guard               */ ackCommand,
        /* CheckMoving         */ ackCommand,
        /* CheckStopped        */ ackCommand,
        /* TripMoving          */ ackCommand,
        /* TripStopped         */ ackCommand,
        /* IncidentMoving      */ ackCommand,
        /* IncidentStopped     */ ackCommand,
        /* IncidentStopped1Min */ ackCommand,
        /* Service             */ ackCommand,
        /* Depleted            */ refuseCommandDepleted,
    }},
    // ExternalPowerConnected -- Decision H1: only wakes the loop.
    {EventKey::ExternalPowerConnected, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ ignore,
        /* IncidentStopped     */ ignore,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // ExternalPowerDisconnected -- Decision H1: only wakes the loop.
    {EventKey::ExternalPowerDisconnected, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ ignore,
        /* IncidentStopped     */ ignore,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // FaultRecorded -- spec change Ch3 10.3, rule 1; Setup waits for the binding HELLO.
    {EventKey::FaultRecorded, {
        /* Setup               */ keepFaultsForHello,
        /* Guard               */ noteFault,
        /* CheckMoving         */ noteFault,
        /* CheckStopped        */ noteFault,
        /* TripMoving          */ noteFault,
        /* TripStopped         */ noteFault,
        /* IncidentMoving      */ noteFault,
        /* IncidentStopped     */ noteFault,
        /* IncidentStopped1Min */ noteFault,
        /* Service             */ noteFault,
        /* Depleted            */ ignore,
    }},
    // TimerCheckLimit -- Notes 10, 19.
    {EventKey::TimerCheckLimit, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ checkLimitReached,
        /* CheckStopped        */ checkLimitReached,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ incidentSearchEnded,
        /* IncidentStopped     */ incidentSearchEnded,
        /* IncidentStopped1Min */ incidentSearchEnded,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // TimerTripRecheck -- Note 20.
    {EventKey::TimerTripRecheck, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ recheckOnTheMove,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ ignore,
        /* IncidentStopped     */ ignore,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // TimerAutosleep -- Note 21.
    {EventKey::TimerAutosleep, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ endTrip,
        /* IncidentMoving      */ ignore,
        /* IncidentStopped     */ ignore,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // TimerParkingFix -- Note 22.
    {EventKey::TimerParkingFix, {
        /* Setup               */ ignore,
        /* Guard               */ captureParkingPoint,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ ignore,
        /* IncidentStopped     */ ignore,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // TimerHeartbeat -- Note 23; table document, draft 3, section 9.1.
    {EventKey::TimerHeartbeat, {
        /* Setup               */ ignore,
        /* Guard               */ sendHeartbeat,
        /* CheckMoving         */ deferHeartbeat,
        /* CheckStopped        */ deferHeartbeat,
        /* TripMoving          */ deferHeartbeat,
        /* TripStopped         */ deferHeartbeat,
        /* IncidentMoving      */ sendHeartbeat,
        /* IncidentStopped     */ sendHeartbeat,
        /* IncidentStopped1Min */ sendHeartbeat,
        /* Service             */ deferHeartbeat,
        /* Depleted            */ ignore,
    }},
    // TimerGnss -- Note 24.
    {EventKey::TimerGnss, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ incidentTrackPoint,
        /* IncidentStopped     */ incidentTrackPoint,
        /* IncidentStopped1Min */ incidentTrackPoint,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // TimerIncidentTx -- Note 24.
    {EventKey::TimerIncidentTx, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ incidentTransmit,
        /* IncidentStopped     */ incidentTransmit,
        /* IncidentStopped1Min */ incidentTransmit,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // TimerStill -- Note 8.
    {EventKey::TimerStill, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ ignore,
        /* IncidentStopped     */ markStillOneMinute,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // TimerMovementConfirm -- Note 32.
    {EventKey::TimerMovementConfirm, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ confirmMovement,
        /* IncidentStopped     */ ignore,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ ignore,
        /* Depleted            */ ignore,
    }},
    // TimerOtaTimeout -- Note 33.
    {EventKey::TimerOtaTimeout, {
        /* Setup               */ ignore,
        /* Guard               */ ignore,
        /* CheckMoving         */ ignore,
        /* CheckStopped        */ ignore,
        /* TripMoving          */ ignore,
        /* TripStopped         */ ignore,
        /* IncidentMoving      */ ignore,
        /* IncidentStopped     */ ignore,
        /* IncidentStopped1Min */ ignore,
        /* Service             */ updateTimedOut,
        /* Depleted            */ ignore,
    }},
    // TimerFaultReport -- spec change Ch3 10.3, rule 2.
    {EventKey::TimerFaultReport, {
        /* Setup               */ ignore,
        /* Guard               */ sendFaultReport,
        /* CheckMoving         */ deferFaultReport,
        /* CheckStopped        */ deferFaultReport,
        /* TripMoving          */ deferFaultReport,
        /* TripStopped         */ deferFaultReport,
        /* IncidentMoving      */ sendFaultReport,
        /* IncidentStopped     */ sendFaultReport,
        /* IncidentStopped1Min */ sendFaultReport,
        /* Service             */ deferFaultReport,
        /* Depleted            */ ignore,
    }},
};

constexpr auto kBuilt = table::build<EventKey, Column, Cell, kEventKeyCount, kColumnCount>(kRows);
static_assert(table::isValid<kBuilt.error.problem, kBuilt.error.row, kBuilt.error.column>);

} // namespace

Cell cellFor(Column column, EventKey key) {
    return kBuilt.cells[static_cast<std::size_t>(key)][static_cast<std::size_t>(column)];
}

} // namespace ubisum::handlers
