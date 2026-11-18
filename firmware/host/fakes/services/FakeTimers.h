#pragma once
#include "CallJournal.h"
#include "core/Timers.h"
#include "core/loop/IMachineTimers.h"
#include "core/loop/LoopConfig.h"
#include "services/FakeClock.h"
#include <array>
#include <cstdint>

namespace ubisum::fakes {

// The timer table as the machine sees it (IMachineTimers). consume() follows
// TimerTable::disarmIfExpired, tolerance included: armed and due within
// kExpiryToleranceUs of the fake clock -> free the entry and true; otherwise
// the notice is stale -> false. A test compares the two at the boundary.
class FakeTimers : public IMachineTimers {
public:
    FakeTimers(CallJournal& j, FakeClock& clock) : j_(j), clock_(clock) {}

    void arm(TimerType t, uint64_t delayUs) override {
        j_.add("arm(%s,%s)", timerName(t), formatUs(delayUs).c_str());
        table[timerIndex(t)] = Entry{true, clock_.now + delayUs};
    }
    void cancel(TimerType t) override {
        j_.add("cancel(%s)", timerName(t));
        table[timerIndex(t)] = Entry{};
    }
    void cancelAll() override {
        j_.add("cancelAll()");
        table.fill(Entry{});
    }
    bool isArmed(TimerType t) const override { return table[timerIndex(t)].armed; }
    bool consume(TimerType t) override {
        ++consumed[timerIndex(t)];
        Entry& e = table[timerIndex(t)];
        if (!e.armed || e.deadlineUs > clock_.now + kExpiryToleranceUs)
            return false;
        e = Entry{};
        return true;
    }

    // --- For tests ---
    bool     armed(TimerType t) const { return table[timerIndex(t)].armed; }
    uint64_t deadline(TimerType t) const { return table[timerIndex(t)].deadlineUs; }
    // The entry comes due now without moving the clock.
    void     makeDue(TimerType t) { table[timerIndex(t)].deadlineUs = clock_.now; }
    void     lose() { table.fill(Entry{}); }  // A reset.

    struct Entry {
        bool     armed = false;
        uint64_t deadlineUs = 0;
    };
    std::array<Entry, kTimerTypeCount> table{};
    std::array<uint32_t, kTimerTypeCount> consumed{};  // consume() calls per type.

private:
    CallJournal& j_;
    FakeClock&   clock_;
};

} // namespace ubisum::fakes
