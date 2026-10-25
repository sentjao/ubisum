#include "Cells.h"
#include "../Rules.h"

namespace ubisum::handlers {

// Note 17: Normal, then the restore table from "not bound".
void recoverCharge(Ctx& c, const Event& /*e*/) {
    c.setPowerMode(PowerMode::Normal);
    restore(c, RestoreCause::Recovered, ResetReason::None);
}

// Not accepted: no reply, no snapshot, the command counter stays; the cloud
// repeats after recovery (finding N6).
void refuseCommandDepleted(Ctx& c, const Event& /*e*/) {
    c.count(Counter::CommandsInDepleted);
    c.ignore();
}

} // namespace ubisum::handlers
