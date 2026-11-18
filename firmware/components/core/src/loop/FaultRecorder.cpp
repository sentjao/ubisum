#include "core/loop/FaultRecorder.h"
#include "FaultRecordCompatibility.h"
#include "core/loop/Crc32.h"

namespace ubisum {

namespace {
constexpr size_t   kRecordCrcLen  = offsetof(FaultRecordData, crc);
constexpr size_t   kCrumbCrcLen   = offsetof(Breadcrumb, crc);
constexpr uint32_t kLastFaultId   = 0xFFFFFFFFu;  // Not handed out: nextFaultId stops here.
constexpr uint16_t kCountSaturated = 0xFFFF;

uint16_t addSaturated(uint16_t a, uint16_t b)
{
    const uint32_t sum = uint32_t{a} + b;
    return sum > kCountSaturated ? kCountSaturated : static_cast<uint16_t>(sum);
}

uint32_t degradingOverflowBit(FaultKind kind, uint16_t detail)
{
    if (kind == FaultKind::ServiceDegraded && detail < kOperationKindCount)
    {
        return 1u << detail;
    }
    return kOtherDegradingOverflowBit;
}

uint32_t firstWord(const ImageFingerprint& image)
{
    return uint32_t{image[0]} | uint32_t{image[1]} << 8 | uint32_t{image[2]} << 16 | uint32_t{image[3]} << 24;
}
}  // namespace

FaultRecorder::FaultRecorder(FaultRecordData& record, Breadcrumb& crumb, ICriticalSection& cs,
                             IFaultEvents& events, IRecordLifeCounter& lives, IRandomSource& random)
    : rec_(record), crumb_(crumb), cs_(cs), events_(events), lives_(lives), random_(random) {}

uint32_t FaultRecorder::recordCrc(const FaultRecordData& d)
{
    return crc32(&d, kRecordCrcLen);
}

uint32_t FaultRecorder::crumbCrc(const Breadcrumb& c)
{
    return crc32(&c, kCrumbCrcLen);
}

uint32_t FaultRecorder::crumbMagicFor(const ImageFingerprint& image)
{
    return kCrumbMagic ^ firstWord(image);
}

bool FaultRecorder::isRecordValid() const
{
    return rec_.magic == kRecordMagic && recordCrc(rec_) == rec_.crc;
}

void FaultRecorder::startLife(uint32_t recordId)
{
    rec_ = FaultRecordData{};
    rec_.magic = kRecordMagic;
    rec_.recordId = recordId;
    rec_.crc = recordCrc(rec_);
}

uint32_t FaultRecorder::unknownLifeId()
{
    return kUnknownLifeBit | random_.next32();
}

void FaultRecorder::initialize(const StartFacts& facts)
{
    crumbMagic_ = crumbMagicFor(facts.image);
    readBreadcrumb(facts.resetReason);
    {
        CriticalGuard g(cs_);
        if (isRecordValid())
        {
            normalizeStoredRecord(rec_);
            rec_.crc = recordCrc(rec_);
            return;
        }
    }
    // Empty after a power loss, or corrupt: a new life. The counter writes
    // flash, so it is asked outside the section; nothing records yet, because
    // every fault source starts after this (decision 4.11). A counter that
    // fails, or one that ran into the unknown-life range, gives an unknown
    // life (4.13, R6-2).
    const std::optional<uint32_t> counted = lives_.takeNext();
    CriticalGuard g(cs_);
    if (counted && *counted != 0 && !isUnknownLife(*counted))
    {
        startLife(*counted);
    }
    else
    {
        startLife(unknownLifeId());
    }
}

void FaultRecorder::readBreadcrumb(ResetReason reason)
{
    const bool crumbValid = crumb_.magic == crumbMagic_ && crumbCrc(crumb_) == crumb_.crc;
    if (!crumbValid)
        return;
    // The breadcrumb explains a hang, so it is read only after one.
    if (crumb_.active && isHangReset(reason))
    {
        crumbAtReset_ = BreadcrumbAtReset{crumb_.eventType, crumb_.state, crumb_.movement, crumb_.power};
    }
    crumb_.active = false;
    crumb_.crc = crumbCrc(crumb_);
}

void FaultRecorder::restartCorruptRecord()
{
    // A bad CRC here means the record was damaged after initialize() without a
    // reset. The flash counter cannot be asked inside the section, so the new
    // life is an unknown one with a random number: its rows can never pass
    // for rows of another life, nor be removed by another life's late ack
    // (open question 4 of the spec change log; A2b review, R6-2).
    startLife(unknownLifeId());
}

FaultRow* FaultRecorder::findLiveRow(FaultKind kind, uint16_t detail)
{
    for (FaultRow& row : rec_.rows)
    {
        if (row.state == FaultRowState::Live && row.kind == kind && row.detail == detail)
            return &row;
    }
    return nullptr;
}

FaultRow* FaultRecorder::findFreeRow()
{
    for (FaultRow& row : rec_.rows)
    {
        if (row.state == FaultRowState::Free)
            return &row;
    }
    return nullptr;
}

FaultRow* FaultRecorder::findNewestLiveOrdinaryRow()
{
    FaultRow* newest = nullptr;
    for (FaultRow& row : rec_.rows)
    {
        if (row.state != FaultRowState::Live || isProtectionDegrading(row.kind))
            continue;
        if (newest == nullptr || row.faultId > newest->faultId)
        {
            newest = &row;
        }
    }
    return newest;
}

void FaultRecorder::fillNewRow(FaultRow& row, FaultKind kind, uint16_t detail)
{
    row = FaultRow{};
    row.faultId = rec_.nextFaultId++;
    row.kind = kind;
    row.state = FaultRowState::Live;
    row.detail = detail;
    row.count = 1;
}

bool FaultRecorder::countOverflow(FaultKind kind, uint16_t detail, uint16_t faults)
{
    rec_.live.overflowCount = addSaturated(rec_.live.overflowCount, faults);
    if (!isProtectionDegrading(kind))
        return false;
    const uint32_t bit = degradingOverflowBit(kind, detail);
    const bool isNewBit = (rec_.newDegradedMask & bit) == 0;
    rec_.newDegradedMask |= bit;
    return isNewBit;
}

void FaultRecorder::record(FaultKind kind, uint16_t detail)
{
    // The machine hears only of a new row or a new degraded bit: a repeat of a
    // live row only counts. Otherwise a fault at every attempt to sleep (a
    // snapshot write on dead flash) would cancel every sleep.
    bool shouldNotify = false;
    {
        CriticalGuard g(cs_);
        // Validate magic AND CRC before trusting the record: a record with good
        // magic but a bad CRC must not be incremented and re-CRC'd into a
        // clean-looking report (review-2 K8).
        if (!isRecordValid())
        {
            restartCorruptRecord();
        }

        // The same kind + detail not yet in a report: one more of it. A frozen
        // row never grows -- a fault during a session must not vanish with the
        // ack of a report that did not carry it (Ch3 11.2).
        FaultRow* row = findLiveRow(kind, detail);
        if (row != nullptr)
        {
            row->count = addSaturated(row->count, 1);
        }
        else if (rec_.nextFaultId == kLastFaultId)
        {
            // 2^32 rows in one life cannot happen; if it ever does, no id is
            // reused: the fault is counted as overflow.
            shouldNotify = countOverflow(kind, detail, 1);
        }
        else if (FaultRow* free = findFreeRow())
        {
            fillNewRow(*free, kind, detail);
            shouldNotify = true;
        }
        else if (FaultRow* victim = isProtectionDegrading(kind) ? findNewestLiveOrdinaryRow() : nullptr)
        {
            // A degrading fault gets a row at any cost: the newest live ordinary
            // row goes to the overflow count -- it is not at the server yet, so
            // nothing the server holds is lost (Ch3 11.6).
            countOverflow(victim->kind, victim->detail, victim->count);
            fillNewRow(*victim, kind, detail);
            shouldNotify = true;
        }
        else
        {
            shouldNotify = countOverflow(kind, detail, 1);
        }
        rec_.crc = recordCrc(rec_);  // Rows and CRC in the same section (G7).
    }
    // After the section: the port's flag is an atomic and its doorbell takes
    // no lock.
    if (shouldNotify)
    {
        events_.faultRecorded();
    }
}

void FaultRecorder::announceUrgentFaultLostInSleep()
{
    if (hasNewDegradingRows())
    {
        events_.faultRecorded();
    }
}

void FaultRecorder::noteGuardLateness(uint64_t lateUs)
{
    const uint64_t ms = lateUs / 1000;
    const uint16_t lateMs = ms > kCountSaturated ? kCountSaturated : static_cast<uint16_t>(ms);
    CriticalGuard g(cs_);
    if (!isRecordValid())
    {
        restartCorruptRecord();
    }
    if (lateMs > rec_.live.maxGuardLateMs)
    {
        rec_.live.maxGuardLateMs = lateMs;
    }
    rec_.crc = recordCrc(rec_);
}

void FaultRecorder::beginHandling(EventType eventType, State state, Movement movement, PowerMode power)
{
    crumb_.magic = crumbMagic_;
    crumb_.eventType = static_cast<uint16_t>(eventType);
    crumb_.state = static_cast<uint8_t>(state);
    crumb_.movement = static_cast<uint8_t>(movement);
    crumb_.power = static_cast<uint8_t>(power);
    crumb_.active = true;
    crumb_.crc = crumbCrc(crumb_);
}

void FaultRecorder::endHandling()
{
    crumb_.active = false;
    crumb_.crc = crumbCrc(crumb_);
}

FaultReportSnapshot FaultRecorder::freezeForReport()
{
    FaultReportSnapshot snap;
    CriticalGuard g(cs_);
    if (!isRecordValid())
    {
        restartCorruptRecord();
    }

    // One step under one section (Ch3 11.3): freeze, then copy. A fault that
    // comes after this section gets a new live row and waits for the next
    // report; none can land between the freeze and the copy.
    for (FaultRow& row : rec_.rows)
    {
        if (row.state == FaultRowState::Live)
        {
            row.state = FaultRowState::Frozen;
        }
    }

    freezeAccumulators();
    sendNewDegradedBits();

    snap.recordId = rec_.recordId;
    for (const FaultRow& row : rec_.rows)
    {
        if (row.state == FaultRowState::Frozen)
        {
            snap.rows[snap.rowCount++] = row;
        }
    }
    snap.accumulatorsId = rec_.frozenId;
    snap.accumulators = rec_.frozen;
    snap.degradedMaskId = rec_.sentDegradedId;
    snap.degradedMask = rec_.sentDegradedMask;
    rec_.crc = recordCrc(rec_);
    return snap;
}

void FaultRecorder::freezeAccumulators()
{
    // A frozen set still waits for its ack: it goes again unchanged, and the
    // live values wait for the next report. Adding them in would make the
    // server count the old part twice (spec change log 4.14).
    if (rec_.frozenId != 0)
        return;
    const FaultAccumulators& l = rec_.live;
    const bool empty = l.overflowCount == 0 && l.maxGuardLateMs == 0;
    if (empty)
        return;
    // No id left (2^32 in one life cannot happen): the values stay live.
    if (rec_.nextFaultId == kLastFaultId)
        return;
    rec_.frozen = l;
    rec_.frozenId = rec_.nextFaultId++;
    rec_.live = FaultAccumulators{};
}

void FaultRecorder::sendNewDegradedBits()
{
    // Which services gave up is a set: sending a bit again is harmless, so the
    // new bits never wait behind an unacknowledged report -- they join the
    // sent mask now, and no longer count as "new" (A2b review, R6-1). Only a
    // mask that grew needs a new id: the server then acknowledges the mask
    // that holds every bit, and a late ack of a smaller one cannot clear it.
    if (rec_.newDegradedMask == 0)
        return;
    const uint32_t merged = rec_.sentDegradedMask | rec_.newDegradedMask;
    if (merged != rec_.sentDegradedMask)
    {
        // No id left (2^32 in one life cannot happen): the bits stay new.
        if (rec_.nextFaultId == kLastFaultId)
            return;
        rec_.sentDegradedMask = merged;
        rec_.sentDegradedId = rec_.nextFaultId++;
    }
    rec_.newDegradedMask = 0;
}

void FaultRecorder::markReported(uint32_t recordId, std::span<const uint32_t> faultIds)
{
    CriticalGuard g(cs_);
    if (!isRecordValid())
        return;
    // An ack for another life: its ids mean other rows (Ch3 11.4).
    if (recordId != rec_.recordId)
        return;

    for (const uint32_t id : faultIds)
    {
        for (FaultRow& row : rec_.rows)
        {
            // Only a frozen row can be acknowledged: a live one was never sent.
            if (row.state == FaultRowState::Frozen && row.faultId == id)
            {
                row = FaultRow{};
            }
        }
        if (rec_.frozenId != 0 && rec_.frozenId == id)
        {
            rec_.frozen = FaultAccumulators{};
            rec_.frozenId = 0;
        }
        if (rec_.sentDegradedId != 0 && rec_.sentDegradedId == id)
        {
            rec_.sentDegradedMask = 0;
            rec_.sentDegradedId = 0;
        }
    }
    rec_.crc = recordCrc(rec_);
}

bool FaultRecorder::hasOutstandingRows() const
{
    CriticalGuard g(cs_);
    if (!isRecordValid())
        return false;
    for (const FaultRow& row : rec_.rows)
    {
        if (row.state != FaultRowState::Free)
            return true;
    }
    const bool countedOverflow = rec_.live.overflowCount != 0 ||
                                 (rec_.frozenId != 0 && rec_.frozen.overflowCount != 0);
    const bool degradedBits = rec_.newDegradedMask != 0 || rec_.sentDegradedId != 0;
    return countedOverflow || degradedBits;
}

bool FaultRecorder::hasNewDegradingRows() const
{
    CriticalGuard g(cs_);
    if (!isRecordValid())
        return false;
    for (const FaultRow& row : rec_.rows)
    {
        if (row.state == FaultRowState::Live && isProtectionDegrading(row.kind))
            return true;
    }
    return rec_.newDegradedMask != 0;
}

} // namespace ubisum
