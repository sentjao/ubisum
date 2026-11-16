#include "Cells.h"
#include "../Rules.h"

namespace ubisum::handlers {

// Note 22: once per parking.
void captureParkingPoint(Ctx& c, const Event& /*e*/) {
    c.captureParkingPoint();
}

// An update starts only in Guard. In this order: a sane limit -- an error in
// the command comes first; an empty outbox -- the facts go out before the
// update, and an ACK means "started", nothing is kept for later; enough
// charge.
void startUpdate(Ctx& c, const Event& e) {
    const CmdSeq seq = e.cmdSeq();
    c.acceptCommand(seq);
    const uint64_t limit = c.updateLimitUs(seq);
    if (!isValidUpdateLimit(limit))
    {
        c.nack(seq, NackReason::InvalidLimit);
        return;
    }
    if (!c.isOutboxEmpty())
    {
        c.nack(seq, NackReason::Busy);
        return;
    }
    if (!c.canUpdate())
    {
        c.nack(seq, NackReason::LowBattery);
        return;
    }
    c.go(State::Service, Movement::Stopped, StateReason::OtaCommand);
    c.ack(seq);
    c.startUpdate(seq);
    c.arm(TimerType::OtaTimeout, limit);
}

} // namespace ubisum::handlers
