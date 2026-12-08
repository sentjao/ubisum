#pragma once
#include "core/Timers.h"
#include "core/loop/ServiceTimer.h"
#include <cstddef>
#include <cstdint>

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
// table written before reads as empty, not shifted; 4 -- ServiceTimer::SessionRetry,
// the table one entry longer.
inline constexpr uint16_t kTimerTableFormat = 4;

} // namespace ubisum
