#include "Cells.h"

namespace ubisum::handlers {

namespace {

// OTA_REPORT, Guard OtaFailed, a session at once (findings N3, N11).
void updateFailed(Ctx& c, OtaOutcome outcome) {
    OutboxItem report = c.item(MessageType::OtaReport);
    report.ota = outcome;
    c.go(State::Guard, Movement::Stopped, StateReason::OtaFailed);  // Aborts the update.
    c.enqueue(report);
    c.session();
}

} // namespace

// Note 18.
void updateFinished(Ctx& c, const Event& e) {
    c.st().otaActive = false;  // Nothing left to abort.
    if (e.ota() == OtaOutcome::Success)
    {
        c.reboot();  // Self-test and report are the next start.
    }
    else
    {
        updateFailed(c, e.ota());
    }
}

// Note 33: the update service went silent.
void updateTimedOut(Ctx& c, const Event& /*e*/) {
    updateFailed(c, OtaOutcome::Timeout);
}

} // namespace ubisum::handlers
