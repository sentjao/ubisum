#pragma once
#include "core/Event.h"
#include "core/loop/IPorts.h"
#include "core/loop/IWakeSignal.h"
#include "core/loop/ports/IFaultEvents.h"
#include <atomic>
#include <optional>

namespace ubisum {

// The fault port: a flag, set by the fault record after its critical section,
// taken by the loop. A plain atomic, so the record's section never touches a
// port lock.
class FaultEventPort : public IFaultEvents, public IEventPort {
public:
    explicit FaultEventPort(IWakeSignal& wake) : wake_(wake) {}

    void faultRecorded() override
    {
        pending_.store(true, std::memory_order_release);
        wake_.ring();
    }

    std::optional<Event> take() override
    {
        if (!pending_.exchange(false, std::memory_order_acq_rel))
            return std::nullopt;
        return Event::createFaultRecorded();
    }
    bool nonEmpty() const override { return pending_.load(std::memory_order_acquire); }
    bool owns(EventType t) const override { return t == EventType::FaultRecorded; }

    // Takes the flag off without an event: for the start that restores the
    // machine, which takes the whole record into account anyway.
    void clear() { pending_.store(false, std::memory_order_release); }

private:
    IWakeSignal&      wake_;
    std::atomic<bool> pending_{false};
};

} // namespace ubisum
