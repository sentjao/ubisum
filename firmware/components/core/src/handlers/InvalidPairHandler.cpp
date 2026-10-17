#include "InvalidPairHandler.h"

namespace ubisum::handlers {

// The event is not handled: the position is broken, and any cell would be a
// guess. Counter and an error line; the invariant tests check it never happens.
void InvalidPairHandler::handle(Ctx& c, const Event& /*e*/) const {
    c.count(Counter::InvalidPair);
    c.logError("invalid (state, movement) pair; event dropped");
}

} // namespace ubisum::handlers
