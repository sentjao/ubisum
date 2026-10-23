#include "core/loop/TimerService.h"
#include "core/loop/LoopConfig.h"
#include <algorithm>
#include <cassert>

namespace ubisum {

namespace {

// Lay-out order on equal deadlines: Gnss before IncidentTx (HLD B.2), then by id.
int tieRank(TimerEntryId id) {
    if (id == entryId(TimerType::Gnss)) return 0;
    if (id == entryId(TimerType::IncidentTx)) return 1;
    return 2;
}

ServiceTimer serviceOf(TimerEntryId id) {
    return static_cast<ServiceTimer>(id - kTimerTypeCount);
}

TimerType machineOf(TimerEntryId id) {
    return static_cast<TimerType>(id);
}

}  // namespace

TimerService::TimerService(const TimerServiceDeps& d)
    : table_(d.data), data_(d.data), lock_(d.lock), alarm_(d.alarm), port_(d.port),
      wake_(d.wake), clock_(d.clock), faults_(d.faults), health_(d.health), tasks_(d.tasks),
      loopTask_(d.tasks.current()) {}

void TimerService::bindOwner(ServiceTimer t, IServiceTimerSink& sink, const ActivitySource& owner) {
    owners_[static_cast<size_t>(t)] = Owner{&sink, &owner};
}

void TimerService::clearOnResetPath() {
    {
        LockGuard g(lock_);
        table_.clear();
        notes_ = {};
        ++alarmGen_;
    }
    applyAlarm();
}

void TimerService::start() {
    for (const Owner& o : owners_) {
        assert(o.sink && o.source && "every ServiceTimer needs its owner bound before start()");
        (void)o;
    }
    LayoutResult r;
    {
        LockGuard g(lock_);
        if (data_.formatVersion != kTimerTableFormat) table_.clear();  // Another firmware's table.
        r = layoutLocked(clock_.nowMonotonicUs());
        ++alarmGen_;
    }
    finishLayout(r, /*fromLoop*/ false);
    applyAlarm();
}

void TimerService::onAlarm() {
    // Early alarm (H3 rule 1): nothing expired yet, applyAlarm() re-arms for the
    // remainder. Late alarm (rule 2): the loop may already have laid it out.
    LayoutResult r;
    {
        LockGuard g(lock_);
        r = layoutLocked(clock_.nowMonotonicUs());
        ++alarmGen_;
    }
    finishLayout(r, /*fromLoop*/ false);
    applyAlarm(/*fromAlarm*/ true);
}

void TimerService::layoutExpired() {
    LayoutResult r;
    uint32_t dropped = 0;
    {
        LockGuard g(lock_);
        // The clock is read here, under the mutex, like every other writer of
        // the notice moments: no stored moment can be newer than this one (P1).
        const uint64_t nowUs = clock_.nowMonotonicUs();
        r = layoutLocked(nowUs);
        dropped = staleCheckLocked(nowUs);
        if (r.posted || r.notifyMask || dropped) ++alarmGen_;
    }
    for (TimerEntryId id = 0; id < kTimerEntryCount; ++id) {
        if (dropped & (1u << id)) faults_.record(FaultKind::StaleTimerEntry, id);  // Outside the mutex.
    }
    finishLayout(r, /*fromLoop*/ true);
    if (r.posted || r.notifyMask || dropped) applyAlarm();  // Re-target past laid-out entries.
}

TimerService::LayoutResult TimerService::layoutLocked(uint64_t nowUs) {
    // Collect the expired ids, then lay them out in order.
    std::array<TimerEntryId, kTimerEntryCount> ids{};
    size_t n = 0;
    for (TimerEntryId id = 0; id < kTimerEntryCount; ++id) {
        if (table_.isExpired(id, nowUs)) ids[n++] = id;
    }
    std::sort(ids.begin(), ids.begin() + static_cast<std::ptrdiff_t>(n),
              [&](TimerEntryId a, TimerEntryId b) {
                  const uint64_t da = table_.deadline(a), db = table_.deadline(b);
                  if (da != db) return da < db;
                  if (tieRank(a) != tieRank(b)) return tieRank(a) < tieRank(b);
                  return a < b;
              });

    LayoutResult r;
    for (size_t i = 0; i < n; ++i) {
        const TimerEntryId id = ids[i];
        Notice& note = notes_[id];
        if (isMachineEntry(id)) {
            if (port_.put(machineOf(id))) r.posted = true;  // Dupe not put (G14).
            if (!note.notifiedAtUs) note.notifiedAtUs = nowUs;  // First lay-out only (L1).
        } else {
            if (note.notified) continue;  // Merged: one notice until taken (I4 p.5).
            note.notified = true;
            const Owner& o = owners_[static_cast<size_t>(serviceOf(id))];
            observeOwnerLocked(note, o.source, nowUs);  // An observation point of the owner (L1).
            r.notifyMask |= 1u << static_cast<size_t>(serviceOf(id));
        }
    }
    return r;
}

uint32_t TimerService::staleCheckLocked(uint64_t nowUs) {
    uint32_t dropped = 0;
    for (TimerEntryId id = 0; id < kTimerEntryCount; ++id) {
        if (!table_.isArmed(id)) continue;
        Notice& note = notes_[id];
        bool stale = false;
        if (isMachineEntry(id)) {
            // Laid out and still not consumed long after the first lay-out:
            // the machine broke H2 (it consumes every Timer in that handle()).
            // While the breach lasts the entry is laid out again each pass --
            // a program error, bounded by kStaleEntryUs (spec 8).
            stale = note.notifiedAtUs && elapsedUs(nowUs, *note.notifiedAtUs) > kStaleEntryUs;
        } else if (note.notified) {
            const Owner& o = owners_[static_cast<size_t>(serviceOf(id))];
            observeOwnerLocked(note, o.source, nowUs);
            if (note.freeSinceUs)
            {
                stale = elapsedUs(nowUs, *note.freeSinceUs) > kStaleEntryUs;
            }
        }
        if (stale) {
            table_.cancel(id);
            resetNotice(id);
            dropped |= 1u << id;
        }
    }
    return dropped;
}

// One look at the owner of a notified job (J3, L1, P4). Busy: the count stops,
// it will take the entry when done. Free: the count runs from the first moment
// it was seen free -- unless it started an operation since that moment, which
// means it was busy in between although both looks saw it free; then the count
// starts again from now.
void TimerService::observeOwnerLocked(Notice& note, const ActivitySource* owner, uint64_t nowUs)
{
    if (!owner)
        return;
    if (owner->busy())
    {
        note.freeSinceUs.reset();
        return;
    }
    const uint32_t starts = owner->operationsStarted();
    if (!note.freeSinceUs || note.ownerStarts != starts)
    {
        note.freeSinceUs = nowUs;
        note.ownerStarts = starts;
    }
}

// An entry that counts as expired but was never laid out (P3): the alarm's
// lay-out read the clock a moment before it ripened, and the re-arm, a moment
// later, skips it as expired.
bool TimerService::anyRipenedUnnotifiedLocked(uint64_t nowUs) const
{
    for (TimerEntryId id = 0; id < kTimerEntryCount; ++id)
    {
        if (!table_.isExpired(id, nowUs))
            continue;
        const Notice& note = notes_[id];
        const bool laidOut = isMachineEntry(id) ? note.notifiedAtUs.has_value() : note.notified;
        if (!laidOut)
            return true;
    }
    return false;
}

void TimerService::finishLayout(const LayoutResult& r, bool fromLoop) {
    // The loop is already in a pass when it lays out itself: no ring needed.
    if (r.posted && !fromLoop) wake_.ring();
    for (size_t i = 0; i < kServiceTimerCount; ++i) {
        if (r.notifyMask & (1u << i)) {
            owners_[i].sink->onServiceTimerDue(static_cast<ServiceTimer>(i));  // Outside the mutex.
        }
    }
}

std::optional<uint64_t> TimerService::nextFutureLocked(uint64_t nowUs) const {
    std::optional<uint64_t> earliest;
    for (TimerEntryId id = 0; id < kTimerEntryCount; ++id) {
        if (table_.isArmed(id) && !table_.isExpired(id, nowUs)) {
            const uint64_t d = table_.deadline(id);
            if (!earliest || d < *earliest) earliest = d;
        }
    }
    return earliest;
}

void TimerService::applyAlarm(bool fromAlarm) {
    // setAt() goes outside the mutex (J9). If another task changed the table
    // between our read and our setAt, the generation moved: compute again, so the
    // last setAt always reflects the latest table.
    for (;;) {
        uint32_t gen;
        std::optional<uint64_t> target;
        bool ripened = false;
        {
            LockGuard g(lock_);
            gen = alarmGen_;
            const uint64_t nowUs = clock_.nowMonotonicUs();
            target = nextFutureLocked(nowUs);
            ripened = anyRipenedUnnotifiedLocked(nowUs);
        }
        if (target) alarm_.setAt(*target);
        else        alarm_.clear();
        if (ripened)
        {
            // The alarm will not come for it: the loop's own lay-out (J2) takes
            // it in the pass this ring starts (P3).
            wake_.ring();
            if (fromAlarm)
            {
                health_.noteRipenedUnnotified();
            }
        }
        LockGuard g(lock_);
        if (gen == alarmGen_) return;
    }
}

bool TimerService::armAllowed(std::optional<ServiceTimer> service) const {
    if (tasks_.current() == loopTask_) return true;
    if (!service) return false;
    const Owner& o = owners_[static_cast<size_t>(*service)];
    return o.source && o.source->busy();
}

// --- IMachineTimers ----------------------------------------------------------

void TimerService::arm(TimerType type, uint64_t delayUs) {
    if (!armAllowed(std::nullopt)) faults_.recordContract(ContractId::ArmOutsideLoopOrBusy);
    {
        LockGuard g(lock_);
        table_.arm(type, clock_.nowMonotonicUs() + delayUs);
        resetNotice(entryId(type));
        ++alarmGen_;
    }
    applyAlarm();
}

void TimerService::cancel(TimerType type) {
    {
        LockGuard g(lock_);
        table_.cancel(type);
        resetNotice(entryId(type));
        ++alarmGen_;
    }
    applyAlarm();
}

void TimerService::cancelAll() {
    {
        LockGuard g(lock_);
        table_.cancelAllMachine();
        for (size_t i = 0; i < kTimerTypeCount; ++i) resetNotice(static_cast<TimerEntryId>(i));
        ++alarmGen_;
    }
    applyAlarm();
}

bool TimerService::isArmed(TimerType type) const {
    LockGuard g(lock_);
    return table_.isArmed(type);
}

bool TimerService::consume(TimerType type) {
    LockGuard g(lock_);
    const bool r = table_.disarmIfExpired(type, clock_.nowMonotonicUs());
    resetNotice(entryId(type));  // At any outcome (L5).
    return r;
}

// --- IServiceTimers ----------------------------------------------------------

void TimerService::arm(ServiceTimer t, uint64_t delayUs) {
    if (!armAllowed(t)) faults_.recordContract(ContractId::ArmOutsideLoopOrBusy);
    {
        LockGuard g(lock_);
        table_.arm(entryId(t), clock_.nowMonotonicUs() + delayUs);
        resetNotice(entryId(t));  // A re-armed entry is notified afresh (L5).
        ++alarmGen_;
    }
    applyAlarm();
}

void TimerService::cancel(ServiceTimer t) {
    {
        LockGuard g(lock_);
        table_.cancel(entryId(t));
        resetNotice(entryId(t));
        ++alarmGen_;
    }
    applyAlarm();
}

bool TimerService::consume(ServiceTimer t) {
    LockGuard g(lock_);
    const bool r = table_.disarmIfExpired(entryId(t), clock_.nowMonotonicUs());
    resetNotice(entryId(t));  // At any outcome (L5).
    return r;
}

// --- ITimerSchedule ----------------------------------------------------------

std::optional<uint64_t> TimerService::nextDeadline() const {
    LockGuard g(lock_);
    std::optional<uint64_t> earliest;
    for (TimerEntryId id = 0; id < kTimerEntryCount; ++id) {
        if (!table_.isArmed(id)) continue;
        // A machine entry already in the port is held by the non-empty port.
        if (isMachineEntry(id) && port_.contains(machineOf(id))) continue;
        const uint64_t d = table_.deadline(id);
        if (!earliest || d < *earliest) earliest = d;
    }
    return earliest;
}

} // namespace ubisum
