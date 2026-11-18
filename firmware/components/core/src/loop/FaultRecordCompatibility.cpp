#include "FaultRecordCompatibility.h"
#include "core/Event.h"
#include "core/ResetReason.h"
#include "core/loop/FaultDetail.h"
#include "core/loop/FaultKind.h"
#include "core/loop/TimerTableData.h"

namespace ubisum {

namespace {

uint16_t addSaturated(uint16_t a, uint16_t b)
{
    const uint32_t sum = uint32_t{a} + b;
    return sum > 0xFFFFu ? uint16_t{0xFFFF} : static_cast<uint16_t>(sum);
}

bool isKnownKind(FaultKind kind)
{
    switch (kind) {
        case FaultKind::SourceLimit:
        case FaultKind::OperationTimeout:
        case FaultKind::AwakeLimit:
        case FaultKind::WatchdogReset:
        case FaultKind::PanicReset:
        case FaultKind::SafeMode:
        case FaultKind::StaleTimerEntry:
        case FaultKind::ContractViolation:
        case FaultKind::ServiceDegraded:
        case FaultKind::StorageReadFailed:
        case FaultKind::StorageWriteFailed:
        case FaultKind::StateMachineError:
        case FaultKind::SnapshotLost:
        case FaultKind::SnapshotPartial:
        case FaultKind::SnapshotNotWritten:
            return true;
    }
    return false;
}

bool isKnownRowState(FaultRowState state)
{
    switch (state) {
        case FaultRowState::Free:
        case FaultRowState::Live:
        case FaultRowState::Frozen:
            return true;
    }
    return false;
}

// The detail as this image can read it. Kinds whose detail is an enumeration
// or an index get kDetailNotSet for a value outside it; an error code or a
// number is kept as it is: any value is valid there.
uint16_t normalizeDetail(FaultKind kind, uint16_t detail)
{
    const auto below = [detail](size_t count) {
        return detail < count ? detail : kDetailNotSet;
    };
    switch (kind) {
        case FaultKind::SourceLimit:
            return below(kEventTypeCount);
        case FaultKind::OperationTimeout:
        case FaultKind::ServiceDegraded:
            return below(kOperationKindCount);
        case FaultKind::AwakeLimit:
            return below(kAwakeLimitDetails);
        case FaultKind::WatchdogReset:
        case FaultKind::PanicReset:
            if (detail <= 0xFF && isKnownResetReason(static_cast<ResetReason>(detail)))
                return detail;
            return kDetailNotSet;
        case FaultKind::StaleTimerEntry:
            return below(kTimerEntryCount);
        case FaultKind::ContractViolation:
            return below(kContractViolationKindCount);
        case FaultKind::StateMachineError:
            return below(kStateMachineErrorKindCount);
        case FaultKind::SnapshotPartial:
            return static_cast<uint16_t>(detail & ((1u << kSnapshotFieldCount) - 1));
        case FaultKind::SafeMode:
        case FaultKind::StorageReadFailed:
        case FaultKind::StorageWriteFailed:
        case FaultKind::SnapshotLost:
        case FaultKind::SnapshotNotWritten:
            return detail;
    }
    return detail;
}

// Bits above the last OperationKind other than bit 31 belong to a newer
// image: they become bit 31, "another service gave up".
uint32_t normalizeDegradedMask(uint32_t mask)
{
    const uint32_t known = (1u << kOperationKindCount) - 1;
    if ((mask & ~known & ~kOtherDegradingOverflowBit) == 0)
        return mask;
    return (mask & known) | kOtherDegradingOverflowBit;
}

}  // namespace

void normalizeStoredRecord(FaultRecordData& rec)
{
    for (FaultRow& row : rec.rows)
    {
        if (row.state == FaultRowState::Free)
            continue;
        if (!isKnownRowState(row.state) || !isKnownKind(row.kind))
        {
            // Only a live row's faults are sure never to have reached the
            // server: a frozen row -- or one whose state is unknown -- may
            // have been counted already, and its faults under a new number
            // would be counted twice. Unknown counts as urgent either way.
            if (row.state == FaultRowState::Live)
            {
                rec.live.overflowCount = addSaturated(rec.live.overflowCount, row.count);
            }
            rec.newDegradedMask |= kOtherDegradingOverflowBit;
            row = FaultRow{};
            continue;
        }
        row.detail = normalizeDetail(row.kind, row.detail);
    }
    rec.newDegradedMask = normalizeDegradedMask(rec.newDegradedMask);
    rec.sentDegradedMask = normalizeDegradedMask(rec.sentDegradedMask);
}

}  // namespace ubisum
