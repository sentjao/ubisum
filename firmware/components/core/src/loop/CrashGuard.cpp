#include "core/loop/CrashGuard.h"

namespace ubisum {

CrashGuard::CrashGuard(CrashGuardData& data, FaultRecorder& faults, ForcedSleepState& forced)
    : d_(data), faults_(faults), forced_(forced) {}

void CrashGuard::countFault(ResetReason reason, FaultKind kind) {
    d_.lastReasons[2] = d_.lastReasons[1];
    d_.lastReasons[1] = d_.lastReasons[0];
    d_.lastReasons[0] = reason;
    if (d_.faultsInRow < 0xFF) ++d_.faultsInRow;
    faults_.record(kind, static_cast<uint16_t>(reason));
}

bool CrashGuard::onStart(const StartFacts& facts) {
    if (d_.formatMagic != kFormatMagic) {  // Another format, or never written (I7).
        d_ = CrashGuardData{};
        d_.formatMagic = kFormatMagic;
    }
    bool faulted = false;
    switch (facts.resetReason) {
        case ResetReason::Panic:
            countFault(ResetReason::Panic, FaultKind::PanicReset);
            faulted = true;
            break;
        case ResetReason::Watchdog:
            countFault(ResetReason::Watchdog, FaultKind::WatchdogReset);
            faulted = true;
            break;
        case ResetReason::DeepSleepWake:
            // A normal deep-sleep wake (no forced mark): the previous cycle
            // reached a regular sleep, so it was normal (decision G1).
            if (!facts.forcedSleepMark) {
                d_.faultsInRow = 0;
                forced_.reset();
            }
            break;
        case ResetReason::OtaReboot:
            // A new firmware starts its own count (I7). Without this a device
            // that faulted twice before the update would enter safe mode on the
            // first fault of the new firmware.
            d_.faultsInRow = 0;
            break;
        case ResetReason::PowerOn:
        case ResetReason::Software:
        case ResetReason::ForcedSleep:
        case ResetReason::Brownout:
        case ResetReason::Other:
            // Not a program fault; brownouts have their own counter (HLD 16.3).
            break;
    }
    // Safe mode is entered only on the start that *counted* a fault (spec 12.5,
    // and spec 6 step 3 "faultsInRow >= 3 after a fault"). The wake after a
    // safe-mode pause (DeepSleepWake+mark, or ForcedSleep, or PowerOn) is not a
    // fault, so it gets one normal attempt; a fresh fault then trips safe mode
    // at once because the counter was not reset. Returning on the counter alone
    // would lock the device in safe mode forever (K1).
    return faulted && d_.faultsInRow >= kSafeModeThreshold;
}

} // namespace ubisum
