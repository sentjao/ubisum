#include "Cells.h"
#include "core/loop/LoopConfig.h"

namespace ubisum::handlers {

// Note 22: once per parking.
void captureParkingPoint(Ctx& c, const Event& /*e*/) {
    c.captureParkingPoint();
}

// Note 30: an update starts only in Guard, with a sane limit and enough charge.
void startUpdate(Ctx& c, const Event& e) {
    const CmdSeq seq = e.cmdSeq();
    c.acceptCommand(seq);
    const uint64_t limit = c.updateLimitUs(seq);
    if (limit >= kMaxAwakeServiceUs)
    {
        c.nack(seq, NackReason::InvalidLimit);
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
