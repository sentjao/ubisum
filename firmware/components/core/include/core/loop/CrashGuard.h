#pragma once
#include "core/loop/FaultRecorder.h"
#include "core/loop/ForcedSleepState.h"
#include "core/loop/StartFacts.h"
#include <cstdint>

namespace ubisum {

// Survives a power loss in NVS. formatMagic is the format version (I7): a
// foreign magic means "start from zero".
struct CrashGuardData {
    uint16_t    formatMagic = 0;
    uint8_t     faultsInRow = 0;
    ResetReason lastReasons[3] = {ResetReason::PowerOn, ResetReason::PowerOn, ResetReason::PowerOn};
};

// The fault-loop guard (decision F11, G1, K1, I7). A fault is only a panic or
// a watchdog reset; OTA reboots and brownouts are not. Three in a row, on a
// start that itself was a fault -> safe mode. Every OTA reboot starts the count
// over: the old firmware's faults say nothing about the new one (I7). The counter and the backoff step reset at a start after a normal
// deep-sleep wake, not inside prepareSleep (so a cancelled regular sleep does
// not reset them).
class CrashGuard {
public:
    CrashGuard(CrashGuardData& data, FaultRecorder& faults, ForcedSleepState& forced);

    // Runs at the top of app_main. Returns true if the device must enter safe
    // mode. Records the reset fault for a panic / watchdog.
    bool onStart(const StartFacts& facts);

    uint8_t faultsInRow() const { return d_.faultsInRow; }

    static constexpr uint8_t  kSafeModeThreshold = 3;
    static constexpr uint16_t kFormatMagic = 0xC601;

private:
    void countFault(ResetReason reason, FaultKind kind);

    CrashGuardData&   d_;
    FaultRecorder&    faults_;
    ForcedSleepState& forced_;
};

} // namespace ubisum
