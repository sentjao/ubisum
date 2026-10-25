#include "Cells.h"

namespace ubisum::handlers {

// Note 7: not a transition. The recheck on the move gives way to the
// end-of-trip countdown.
void stopTripMovement(Ctx& c, const Event& /*e*/) {
    c.st().motionStoppedUs = c.now();
    c.setMovement(Movement::Stopped);
    c.cancel(TimerType::TripRecheck);
    c.arm(TimerType::Autosleep, c.config().autoSleepDelayUs);
}

// Note 20: a key check on the move. The start of the movement is kept, so
// such an incident is never short.
void recheckOnTheMove(Ctx& c, const Event& /*e*/) {
    c.go(State::Check, Movement::Moving, StateReason::TripRecheck);
}

// Note 21; entry into Guard arms ParkingFix.
void endTrip(Ctx& c, const Event& /*e*/) {
    c.go(State::Guard, Movement::Stopped, StateReason::TripEnded);
}

} // namespace ubisum::handlers
