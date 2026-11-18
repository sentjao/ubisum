#include "core/loop/CrashGuard.h"

namespace ubisum {

CrashGuard::CrashGuard(ICrashCounterStore& store, IFaultSink& faults, ForcedSleepState& forced)
    : store_(store), faults_(faults), forced_(forced)
{
}

void CrashGuard::load(CrashGuardDecision& decision)
{
    const CrashCounterLoad loaded = store_.load();
    switch (loaded.outcome) {
        case CrashCounterLoad::Outcome::Found:
            if (loaded.data.formatMagic == kFormatMagic)
            {
                d_ = loaded.data;
                replaceUnknownReasons();
                decision.read = CrashGuardDecision::Read::Found;
                return;
            }
            break;
        case CrashCounterLoad::Outcome::Absent:
            break;
        case CrashCounterLoad::Outcome::Failed:
            faults_.record(FaultKind::StorageReadFailed, static_cast<uint16_t>(loaded.errorCode));
            decision.read = CrashGuardDecision::Read::Failed;
            decision.readError = loaded.errorCode;
            break;
    }
    d_ = CrashGuardData{};
    d_.formatMagic = kFormatMagic;
}

void CrashGuard::replaceUnknownReasons()
{
    for (ResetReason& reason : d_.lastReasons)
    {
        if (!isKnownResetReason(reason))
        {
            reason = ResetReason::Other;
        }
    }
}

void CrashGuard::takeOverIfConfirmedImage(const StartFacts& facts)
{
    if (facts.imagePendingVerify || d_.ownerImage == facts.image)
        return;
    d_.ownerImage = facts.image;
    d_.faultsInRow = 0;
}

void CrashGuard::countFault(ResetReason reason, FaultKind kind)
{
    d_.lastReasons[2] = d_.lastReasons[1];
    d_.lastReasons[1] = d_.lastReasons[0];
    d_.lastReasons[0] = reason;
    if (d_.faultsInRow < 0xFF)
    {
        ++d_.faultsInRow;
    }
    faults_.record(kind, static_cast<uint16_t>(reason));
}

bool CrashGuard::count(const StartFacts& facts)
{
    switch (facts.resetReason) {
        case ResetReason::Panic:
            countFault(ResetReason::Panic, FaultKind::PanicReset);
            return true;
        case ResetReason::Watchdog:
            countFault(ResetReason::Watchdog, FaultKind::WatchdogReset);
            return true;
        case ResetReason::DeepSleepWake:
            // Only an ordinary wake has this reason; a wake with the
            // forced-sleep mark comes as ForcedSleep.
            d_.faultsInRow = 0;
            forced_.reset();
            return false;
        case ResetReason::PowerOn:
        case ResetReason::Software:
        case ResetReason::OtaReboot:
        case ResetReason::ForcedSleep:
        case ResetReason::Brownout:
        case ResetReason::Other:
            return false;
    }
    return false;
}

void CrashGuard::saveIfChanged(const CrashGuardData& stored, CrashGuardDecision& decision)
{
    if (d_ == stored)
        return;
    int32_t code = 0;
    for (int attempt = 0; attempt < kWriteAttempts; ++attempt)
    {
        code = store_.save(d_);
        if (code == 0)
        {
            decision.write = CrashGuardDecision::Write::Saved;
            return;
        }
    }
    faults_.record(FaultKind::StorageWriteFailed, static_cast<uint16_t>(code));
    decision.write = CrashGuardDecision::Write::Failed;
    decision.writeError = code;
}

uint8_t CrashGuard::safeModePauseStep() const
{
    if (d_.faultsInRow <= kSafeModeThreshold)
        return 0;
    return static_cast<uint8_t>(d_.faultsInRow - kSafeModeThreshold);
}

CrashGuardDecision CrashGuard::onStart(const StartFacts& facts)
{
    CrashGuardDecision decision;
    load(decision);
    if (decision.read == CrashGuardDecision::Read::Failed)
    {
        decision.faulted = count(facts);
        return decision;
    }
    const CrashGuardData stored = d_;
    takeOverIfConfirmedImage(facts);
    decision.faulted = count(facts);
    saveIfChanged(stored, decision);
    decision.safeMode = decision.faulted && d_.faultsInRow >= kSafeModeThreshold;
    return decision;
}

} // namespace ubisum
