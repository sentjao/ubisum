#pragma once
#include "core/Timers.h"
#include "core/loop/ServiceTimer.h"
#include <cstddef>
#include <cstdint>
#include <optional>

namespace ubisum {

// One table, two groups of entries: the machine's timers, then the services'
// periodic jobs (decision F3, I4). The id of an entry is its index: a TimerType,
// or kTimerTypeCount + ServiceTimer (the same id goes into StaleTimerEntry).
inline constexpr size_t kTimerEntryCount = kTimerTypeCount + kServiceTimerCount;

using TimerEntryId = uint8_t;
constexpr TimerEntryId entryId(TimerType t)    { return static_cast<TimerEntryId>(timerIndex(t)); }
constexpr TimerEntryId entryId(ServiceTimer t) { return static_cast<TimerEntryId>(kTimerTypeCount + static_cast<size_t>(t)); }
constexpr bool isMachineEntry(TimerEntryId id) { return id < kTimerTypeCount; }

struct TimerEntry {
    uint64_t deadlineUs = 0;
    bool     armed = false;
};

// The table's storage: RTC_DATA_ATTR on the board (survives deep sleep, lost on
// a reset), plain memory on the host. A table of another format reads as empty.
struct TimerTableData {
    TimerEntry entries[kTimerEntryCount] = {};
    uint16_t   formatVersion = 0;
};

// The format version (I7): 2 -- service entries added (I4); 3 -- the machine's
// TimerType::FaultReport (A2b): the service entries moved one place up, so a
// table written before reads as empty, not shifted.
inline constexpr uint16_t kTimerTableFormat = 3;

// The table itself: a pure value over the storage -- no threads, no OS, time
// passed in. TimerService wraps it with a mutex, an alarm and the timer port.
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
    // alarm/clock rounding (F8).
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
