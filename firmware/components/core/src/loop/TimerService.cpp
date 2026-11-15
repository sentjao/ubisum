#include "core/loop/TimerService.h"
#include "core/loop/LoopConfig.h"
#include <algorithm>
#include <cassert>

namespace ubisum {

namespace {

// Lay-out order on equal deadlines: Gnss before IncidentTx (the position goes
// out before the incident message that carries it), then by id.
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
    : table_(d.data), data_(d.data), lock_(d.lock), port_(d.port),
      wake_(d.wake), clock_(d.clock), faults_(d.faults), tasks_(d.tasks),
      loopTask_(d.tasks.current()) {}

void TimerService::bindOwner(ServiceTimer t, IServiceTimerSink& sink, const ActivitySource& owner) {
    owners_[static_cast<size_t>(t)] = Owner{&sink, &owner};
}

void TimerService::clearOnResetPath() {
    LockGuard g(lock_);
    table_.clear();
    notes_ = {};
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
    }
    finishLayout(r);
}

void TimerService::layoutExpired() {
    LayoutResult r;
    uint32_t dropped = 0;
    {
        LockGuard g(lock_);
        // The clock is read here, under the mutex, like every other writer of
        // the notice moments: no stored moment can be newer than this one.
        const uint64_t nowUs = clock_.nowMonotonicUs();
        r = layoutLocked(nowUs);
        dropped = staleCheckLocked(nowUs);
    }
    for (TimerEntryId id = 0; id < kTimerEntryCount; ++id) {
        if (dropped & (1u << id)) faults_.record(FaultKind::StaleTimerEntry, id);  // Outside the mutex.
    }
    finishLayout(r);
}

std::optional<uint64_t> TimerService::nextLayoutDeadline() const
{
    LockGuard g(lock_);
    std::optional<uint64_t> earliest;
    for (TimerEntryId id = 0; id < kTimerEntryCount; ++id)
    {
        if (!table_.isArmed(id) || isLaidOutLocked(id))
            continue;
        const uint64_t d = table_.deadline(id);
        if (!earliest || d < *earliest)
        {
            earliest = d;
        }
    }
    return earliest;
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
            port_.put(machineOf(id));  // The port holds one notice per type; a duplicate is not put.
            if (!note.notifiedAtUs)
            {
                note.notifiedAtUs = nowUs;  // The first lay-out starts the count of an untaken entry.
            }
        } else {
            if (note.notified)
                continue;  // One notice until the owner takes it.
            note.notified = true;
            const Owner& o = owners_[static_cast<size_t>(serviceOf(id))];
            observeOwnerLocked(note, o.source, nowUs);  // Telling the owner is a look at it.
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
            // the machine must consume every Timer event in the handle() that
            // takes it. While the breach lasts the entry is laid out again each
            // pass -- a program error, bounded by kStaleEntryUs.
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

// One look at the owner of a notified job. Busy: the count stops,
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

// Laid out: a machine entry has been put into the port (it stays marked until
// consume() or a re-arm), a service entry's owner has been told.
bool TimerService::isLaidOutLocked(TimerEntryId id) const
{
    const Notice& note = notes_[id];
    return isMachineEntry(id) ? note.notifiedAtUs.has_value() : note.notified;
}

void TimerService::finishLayout(const LayoutResult& r) {
    // Lay-out runs on the loop task only, inside a pass or before the loop
    // starts: the loop takes what was put on its own, no ring is needed.
    for (size_t i = 0; i < kServiceTimerCount; ++i) {
        if (r.notifyMask & (1u << i)) {
            owners_[i].sink->onServiceTimerDue(static_cast<ServiceTimer>(i));  // Outside the mutex.
        }
    }
}

// The loop may be waiting until a moment computed before this arm. A ring cuts
// that wait short, and the next pass takes the new deadline into account. On
// the loop task the next wait is computed after the arm anyway. Called after
// the mutex is released.
void TimerService::ringIfArmedFromAnotherTask()
{
    if (tasks_.current() == loopTask_)
        return;
    wake_.ring();
}

bool TimerService::armAllowed(std::optional<ServiceTimer> service) const {
    if (tasks_.current() == loopTask_) return true;
    if (!service) return false;
    const Owner& o = owners_[static_cast<size_t>(*service)];
    return o.source && o.source->busy();
}

// --- IMachineTimers ----------------------------------------------------------

void TimerService::arm(TimerType type, uint64_t delayUs) {
    if (!armAllowed(std::nullopt))
    {
        faults_.recordContract(ContractViolationKind::ArmOutsideLoopOrBusy);
    }
    {
        LockGuard g(lock_);
        table_.arm(type, clock_.nowMonotonicUs() + delayUs);
        resetNotice(entryId(type));
    }
    ringIfArmedFromAnotherTask();
}

void TimerService::cancel(TimerType type) {
    LockGuard g(lock_);
    table_.cancel(type);
    resetNotice(entryId(type));
}

void TimerService::cancelAll() {
    LockGuard g(lock_);
    table_.cancelAllMachine();
    for (size_t i = 0; i < kTimerTypeCount; ++i)
    {
        resetNotice(static_cast<TimerEntryId>(i));
    }
}

bool TimerService::isArmed(TimerType type) const {
    LockGuard g(lock_);
    return table_.isArmed(type);
}

bool TimerService::consume(TimerType type) {
    LockGuard g(lock_);
    const bool r = table_.disarmIfExpired(type, clock_.nowMonotonicUs());
    resetNotice(entryId(type));  // At any outcome: a stale or taken entry starts afresh.
    return r;
}

// --- IServiceTimers ----------------------------------------------------------

void TimerService::arm(ServiceTimer t, uint64_t delayUs) {
    if (!armAllowed(t))
    {
        faults_.recordContract(ContractViolationKind::ArmOutsideLoopOrBusy);
    }
    {
        LockGuard g(lock_);
        table_.arm(entryId(t), clock_.nowMonotonicUs() + delayUs);
        resetNotice(entryId(t));  // A re-armed entry is notified afresh.
    }
    ringIfArmedFromAnotherTask();
}

void TimerService::cancel(ServiceTimer t) {
    LockGuard g(lock_);
    table_.cancel(entryId(t));
    resetNotice(entryId(t));
}

bool TimerService::consume(ServiceTimer t) {
    LockGuard g(lock_);
    const bool r = table_.disarmIfExpired(entryId(t), clock_.nowMonotonicUs());
    resetNotice(entryId(t));  // At any outcome: a stale or taken entry starts afresh.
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
