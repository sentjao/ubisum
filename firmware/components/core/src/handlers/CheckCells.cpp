#include "Cells.h"
#include "../Rules.h"

namespace ubisum::handlers {

// Note 3: while there is no answer, the sensor changes only the movement. Not a
// transition: the key search, its limit and the start of the movement go on.
void stopCheckMovement(Ctx& c, const Event& /*e*/) {
    c.st().motionStoppedUs = c.now();
    c.setMovement(Movement::Stopped);
}

// Note 3: the same movement goes on; its start stays.
void resumeCheckMovement(Ctx& c, const Event& /*e*/) {
    c.setMovement(Movement::Moving);
}

// Note 9.
void checkFoundKey(Ctx& c, const Event& e) {
    ::ubisum::checkFoundKey(c, e.auth());
}

// Note 11: the key service cannot search.
void checkUnverifiable(Ctx& c, const Event& /*e*/) {
    checkEndedWithoutKey(c, StateReason::Unverifiable);
}

// Note 19: no key within the limit.
void checkLimitReached(Ctx& c, const Event& /*e*/) {
    c.count(Counter::ChecksNoKey);
    checkEndedWithoutKey(c, StateReason::NoKey);
}

} // namespace ubisum::handlers
