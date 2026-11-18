#pragma once
#include "core/Timers.h"
#include "core/loop/IMachineTimers.h"
#include <array>
#include <cstdint>

namespace ubisum::fakes {

// The machine's view of the timer service, with a count of the timer notices
// the machine handled, per type: how often it saw each timer. The machine asks
// consume() once for every timer notice it is handed, so the count is the
// count of notices the loop delivered.
class TimerConsumeTap : public IMachineTimers {
public:
    explicit TimerConsumeTap(IMachineTimers& inner) : inner_(inner) {}
    std::array<int, kTimerTypeCount> taken{};
    void arm(TimerType t, uint64_t delayUs) override { inner_.arm(t, delayUs); }
    void cancel(TimerType t) override { inner_.cancel(t); }
    void cancelAll() override { inner_.cancelAll(); }
    bool isArmed(TimerType t) const override { return inner_.isArmed(t); }
    bool consume(TimerType t) override {
        ++taken[timerIndex(t)];
        return inner_.consume(t);
    }
    int operator[](TimerType t) const { return taken[timerIndex(t)]; }

private:
    IMachineTimers& inner_;
};

} // namespace ubisum::fakes
