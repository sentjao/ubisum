#pragma once
#include "core/Timers.h"
#include "core/loop/ServiceTimer.h"
#include "core/loop/TimerTableData.h"
#include <cstddef>
#include <cstdint>
#include <optional>

namespace ubisum {

// The table itself: a pure value over the storage -- no threads, no OS, time
// passed in. TimerService wraps it with a mutex and the timer port.
// No arming numbers: whether a notice is current is decided by the deadline
// against the clock (decision G14).
class TimerTable {
public:
    explicit TimerTable(TimerTableData& data);

    // Empties the table (reset path, spec 6 step 7) and stamps the format.
    void clear();

    void arm(TimerEntryId id, uint64_t deadlineUs);
    void cancel(TimerEntryId id);
    void cancelAllMachine();  // The machine's entries only (entry into DISCHARGED).

    bool     isArmed(TimerEntryId id) const { return d_.entries[id].armed; }
    uint64_t deadline(TimerEntryId id) const { return d_.entries[id].deadlineUs; }

    // Armed and its deadline passed, within the tolerance that absorbs the
    // wait/clock rounding (F8).
    bool isExpired(TimerEntryId id, uint64_t nowUs) const;

    // Expired -> disarm and true; no entry or not yet expired -> false (the
    // notice is stale). This is consume() (F3, G14, A6).
    bool disarmIfExpired(TimerEntryId id, uint64_t nowUs);

    // The earliest armed deadline, INCLUDING expired ones (H3 rule 2).
    std::optional<uint64_t> nextArmedDeadline() const;

    // Convenience for the machine's types.
    void arm(TimerType t, uint64_t deadlineUs)      { arm(entryId(t), deadlineUs); }
    void cancel(TimerType t)                         { cancel(entryId(t)); }
    bool isArmed(TimerType t) const                  { return isArmed(entryId(t)); }
    bool isExpired(TimerType t, uint64_t now) const  { return isExpired(entryId(t), now); }
    bool disarmIfExpired(TimerType t, uint64_t now)  { return disarmIfExpired(entryId(t), now); }

private:
    TimerTableData& d_;
};

} // namespace ubisum
