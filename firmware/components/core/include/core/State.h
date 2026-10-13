#pragma once

namespace ubisum {

// Tracker states (HLD section 5.1). There is no separate "disarmed" state.
enum class State {
    Setup,            // Not bound to an owner yet; waiting for binding.
    Guard,            // Parked and guarded; deep sleep. The main mode.
    Check,            // Movement detected; checking whether it is allowed.
    Trip,             // Movement is allowed.
    Incident,         // Suspected theft.
    Service,          // Firmware update in progress.
    BatteryDepleted,  // Not enough charge even to transmit; waiting for a charger.
};

const char* stateName(State s);

} // namespace ubisum
