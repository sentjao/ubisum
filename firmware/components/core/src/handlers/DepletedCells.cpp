#include "Cells.h"
#include "../Rules.h"

namespace ubisum::handlers {

// Note 17: Normal, then the restore table from "not bound".
void recoverCharge(Ctx& c, const Event& /*e*/) {
    c.setPowerMode(PowerMode::Normal);
    restoreAfterDepleted(c);
}

// The command processor gives the machine no command in Depleted: one that
// arrives here broke that contract. Nothing is done -- no reply, no snapshot,
// the command counter stays -- and the cloud repeats it after recovery.
void refuseCommandDepleted(Ctx& c, const Event& /*e*/) {
    c.recordContractViolation(ContractViolationKind::CommandInDepleted);
    c.logError("command in Depleted; event dropped");
}

} // namespace ubisum::handlers
