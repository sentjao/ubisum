#include "core/loop/TimerTable.h"
#include "core/loop/LoopConfig.h"

namespace ubisum {

TimerTable::TimerTable(TimerTableData& data) : d_(data) {}

void TimerTable::clear() {
    d_ = TimerTableData{};
    d_.formatVersion = kTimerTableFormat;
}

void TimerTable::arm(TimerEntryId id, uint64_t deadlineUs) {
    d_.entries[id].armed = true;
    d_.entries[id].deadlineUs = deadlineUs;
}

void TimerTable::cancel(TimerEntryId id) {
    d_.entries[id].armed = false;
}

void TimerTable::cancelAllMachine() {
    for (size_t i = 0; i < kTimerTypeCount; ++i) d_.entries[i].armed = false;
}

bool TimerTable::isExpired(TimerEntryId id, uint64_t nowUs) const {
    const TimerEntry& e = d_.entries[id];
    return e.armed && e.deadlineUs <= nowUs + kExpiryToleranceUs;
}

bool TimerTable::disarmIfExpired(TimerEntryId id, uint64_t nowUs) {
    if (!isExpired(id, nowUs)) return false;
    d_.entries[id].armed = false;
    return true;
}

std::optional<uint64_t> TimerTable::nextArmedDeadline() const {
    std::optional<uint64_t> earliest;
    for (const TimerEntry& e : d_.entries) {
        if (e.armed && (!earliest || e.deadlineUs < *earliest)) earliest = e.deadlineUs;
    }
    return earliest;
}

} // namespace ubisum
