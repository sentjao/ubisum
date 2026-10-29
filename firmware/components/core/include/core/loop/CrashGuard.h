#pragma once
#include "core/loop/ForcedSleepState.h"
#include "core/loop/ICrashCounterStore.h"
#include "core/loop/IFaultSink.h"
#include "core/loop/StartFacts.h"
#include <cstdint>

namespace ubisum {

// The fault-loop guard: counts program faults in a row across resets and says
// when the device must go to safe mode.
//
// A fault is only a panic or a watchdog reset. An OTA reboot, a brownout, a
// software restart are not; a broken peripheral or a broken store never ends
// in one of these two either -- it is reported, not counted.
//
// The count:
//   - grows by one on a panic or watchdog reset;
//   - goes to 0 on a start after an ordinary deep sleep (the last life
//     reached a regular sleep, so it was a normal one), together with the
//     forced-sleep backoff;
//   - goes to 0 when a confirmed image other than the owner runs: the faults
//     of one firmware say nothing about another. An image that waits to be
//     confirmed does not take the count over: it may still be rolled back;
//   - starts from 0 when no record of this layout is stored.
//
// Safe mode only on a start that itself counted a fault and reached the
// threshold. The start after a safe-mode pause, or after a power cycle, is not
// a fault: it gets one normal attempt with the count kept.
//
// The count is written before onStart() returns, and only when it changed: a
// write after the start would never happen on the safe-mode path, which does
// not come back. A write that fails is tried three more times; then an urgent
// StorageWriteFailed, and this start goes by the count in RAM. A store that
// cannot be read gives an urgent StorageReadFailed, a count of 0, no write and
// no safe mode: a broken flash is not cured by a pause, and safe mode would
// switch off what still works and tell the server "a bug in the code".
class CrashGuard {
public:
    CrashGuard(ICrashCounterStore& store, IFaultSink& faults, ForcedSleepState& forced);

    // True: the device must enter safe mode.
    bool onStart(const StartFacts& facts);

    uint8_t faultsInRow() const { return d_.faultsInRow; }
    // The step of the pause ladder for a safe-mode sleep: 0 at the threshold,
    // one more for every fault in a row beyond it. The count lives in flash,
    // so the pause grows through the resets of a fault loop.
    uint8_t safeModePauseStep() const;

    static constexpr uint8_t  kSafeModeThreshold = 3;
    static constexpr uint16_t kFormatMagic = 0xC602;
    static constexpr int      kWriteAttempts = 4;   // One write and three retries.

private:
    // Reads the stored record into d_; false: the store failed.
    bool load();
    void takeOverIfConfirmedImage(const StartFacts& facts);
    // True: this start was a fault and was counted.
    bool count(const StartFacts& facts);
    void countFault(ResetReason reason, FaultKind kind);
    void saveIfChanged(const CrashGuardData& stored);

    ICrashCounterStore& store_;
    IFaultSink&         faults_;
    ForcedSleepState&   forced_;
    CrashGuardData      d_;
};

} // namespace ubisum
