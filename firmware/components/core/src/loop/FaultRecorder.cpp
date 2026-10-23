#include "core/loop/FaultRecorder.h"
#include "core/loop/Crc32.h"

namespace ubisum {

namespace {
constexpr size_t kRecordCrcLen = offsetof(FaultRecordData, crc);
constexpr size_t kCrumbCrcLen  = offsetof(Breadcrumb, crc);
}  // namespace

FaultRecorder::FaultRecorder(FaultRecordData& record, Breadcrumb& crumb,
                             ICriticalSection& cs, IClock& clock, IWakeSignal& wake)
    : rec_(record), crumb_(crumb), cs_(cs), clock_(clock), wake_(wake) {}

uint32_t FaultRecorder::recordCrc(const FaultRecordData& d) {
    return crc32(&d, kRecordCrcLen);
}

uint32_t FaultRecorder::crumbCrc(const Breadcrumb& c) {
    return crc32(&c, kCrumbCrcLen);
}

// Treats the record as empty if its magic or CRC does not match (garbage after
// a power loss), without clearing it inside record(): record() must stay fast.
void FaultRecorder::ensureRecordValid() {
    if (rec_.magic != kRecordMagic || recordCrc(rec_) != rec_.crc) {
        rec_ = FaultRecordData{};
        rec_.magic = kRecordMagic;
        rec_.crc = recordCrc(rec_);
    }
}

void FaultRecorder::record(FaultKind kind, uint16_t detail) {
    const uint64_t now = clock_.nowMonotonicUs();
    {
        CriticalGuard g(cs_);
        // Validate magic AND CRC before trusting the record: a record with good
        // magic but a bad CRC (garbage after a power loss, or a cross-core panic
        // mid-write) must be reset, not incremented and re-CRC'd into a clean-
        // looking report (review-2 K8). Also covers the first write of a life.
        ensureRecordValid();
        const size_t i = static_cast<size_t>(kind);
        if (rec_.counts[i] != 0xFFFF) ++rec_.counts[i];
        if (kind == FaultKind::OperationTimeout && detail < kOperationKindCount)
        {
            uint16_t& n = rec_.timeoutCounts[detail];
            if (n != 0xFFFF)
            {
                ++n;
            }
        }
        if (!rec_.hasUnreported) {
            rec_.firstKind = kind;
            rec_.firstDetail = detail;
            rec_.firstUs = now;
            rec_.hasUnreported = true;
        }
        rec_.crc = recordCrc(rec_);  // Field and CRC in the same section (G7).
    }
    // No mutex, no lock: a plain atomic after leaving the section (H6), then
    // the doorbell (I1).
    pending_.store(true, std::memory_order_release);
    wake_.ring();
}

void FaultRecorder::noteGuardLateness(uint64_t lateUs)
{
    const uint64_t ms = lateUs / 1000;
    const uint16_t lateMs = ms > 0xFFFF ? uint16_t{0xFFFF} : static_cast<uint16_t>(ms);
    CriticalGuard g(cs_);
    ensureRecordValid();
    if (lateMs > rec_.maxGuardLateMs)
    {
        rec_.maxGuardLateMs = lateMs;
    }
    rec_.crc = recordCrc(rec_);
}

void FaultRecorder::noteRipenedUnnotified()
{
    CriticalGuard g(cs_);
    ensureRecordValid();
    if (rec_.ripenedUnnotified != 0xFFFF)
    {
        ++rec_.ripenedUnnotified;
    }
    rec_.crc = recordCrc(rec_);
}

void FaultRecorder::beginHandling(EventType eventType, State state, Movement movement, PowerMode power) {
    crumb_.magic = kCrumbMagic;
    crumb_.eventType = static_cast<uint16_t>(eventType);
    crumb_.state = static_cast<uint8_t>(state);
    crumb_.movement = static_cast<uint8_t>(movement);
    crumb_.power = static_cast<uint8_t>(power);
    crumb_.active = true;
    crumb_.crc = crumbCrc(crumb_);
}

void FaultRecorder::endHandling() {
    crumb_.active = false;
    crumb_.crc = crumbCrc(crumb_);
}

StartupFaultReport FaultRecorder::takeReport(StartKind kind, ResetReason reason) {
    StartupFaultReport r;

    const bool recordValid = rec_.magic == kRecordMagic && recordCrc(rec_) == rec_.crc;
    if (recordValid && rec_.hasUnreported) {
        r.hasReport = true;
        r.firstKind = rec_.firstKind;
        r.firstDetail = rec_.firstDetail;
        for (size_t i = 0; i < kFaultKindCount; ++i) r.counts[i] = rec_.counts[i];
    }
    if (recordValid)
    {
        // The health counters travel with any report, a fault or not.
        for (size_t i = 0; i < kOperationKindCount; ++i)
        {
            r.timeoutCounts[i] = rec_.timeoutCounts[i];
        }
        r.maxGuardLateMs    = rec_.maxGuardLateMs;
        r.ripenedUnnotified = rec_.ripenedUnnotified;
    }

    // The breadcrumb explains a hang, so it is read only for a watchdog or
    // panic reset, then cleared (G7).
    const bool crumbValid = crumb_.magic == kCrumbMagic && crumbCrc(crumb_) == crumb_.crc;
    if (crumbValid && crumb_.active &&
        (reason == ResetReason::Watchdog || reason == ResetReason::Panic)) {
        r.hasBreadcrumb = true;
        r.crumbEventType = crumb_.eventType;
        r.crumbState = crumb_.state;
        r.crumbMovement = crumb_.movement;
        r.crumbPower = crumb_.power;
    }
    if (crumbValid) {
        crumb_.active = false;
        crumb_.crc = crumbCrc(crumb_);
    }

    // On a reset path the stored moments belong to a previous life and are not
    // read: an unreported report is due now, alongside the HELLO session. In
    // the same life it is due 1 h after the first fault (G8) -- that timing is
    // the machine's T_FAULT_REPORT; here we only say which path applies.
    ensureRecordValid();
    r.dueNow = (kind == StartKind::ColdOrReset) && r.hasReport;
    return r;
}

void FaultRecorder::markReported(uint64_t nowUs) {
    CriticalGuard g(cs_);
    ensureRecordValid();
    for (size_t i = 0; i < kFaultKindCount; ++i) rec_.counts[i] = 0;
    for (size_t i = 0; i < kOperationKindCount; ++i)
    {
        rec_.timeoutCounts[i] = 0;
    }
    rec_.maxGuardLateMs    = 0;
    rec_.ripenedUnnotified = 0;
    rec_.hasUnreported = false;
    rec_.lastReportUs = nowUs;
    rec_.crc = recordCrc(rec_);  // Field and CRC in the same section (G7).
}

} // namespace ubisum
