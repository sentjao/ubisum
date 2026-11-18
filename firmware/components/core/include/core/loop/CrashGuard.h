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
// StorageWriteFailed, and this start goes by the count in RAM: a genuine third
// fault in a row still enters safe mode. A store that cannot be read gives an
// urgent StorageReadFailed; the count starts from 0, this start is still
// counted, nothing is written and safe mode never follows: without the history
// there is no telling a third fault from a first, a broken flash is not cured
// by a pause, and safe mode would switch off what still works and tell the
// server "a bug in the code".
//
// What one start decided, for the caller and its log line.
struct CrashGuardDecision {
    enum class Read : uint8_t {
        Found,    // A record of this layout.
        Absent,   // None, or another layout: the count started from 0.
        Failed,   // The store cannot be read.
    };
    enum class Write : uint8_t {
        NotNeeded,  // The count did not change, or the store could not be read.
        Saved,
        Failed,     // Every attempt failed.
    };

    bool    safeMode   = false;
    bool    faulted    = false;  // This start was a fault and was counted.
    Read    read       = Read::Absent;
    int32_t readError  = 0;
    Write   write      = Write::NotNeeded;
    int32_t writeError = 0;
};

class CrashGuard {
public:
    CrashGuard(ICrashCounterStore& store, IFaultSink& faults, ForcedSleepState& forced);

    CrashGuardDecision onStart(const StartFacts& facts);

    uint8_t faultsInRow() const { return d_.faultsInRow; }
    // The step of the pause ladder for a safe-mode sleep: 0 at the threshold,
    // one more for every fault in a row beyond it. The count lives in flash,
    // so the pause grows through the resets of a fault loop.
    uint8_t safeModePauseStep() const;

    static constexpr uint8_t  kSafeModeThreshold = 3;
    static constexpr uint16_t kFormatMagic = 0xC602;
    static constexpr int      kWriteAttempts = 4;   // One write and three retries.

private:
    // Reads the stored record into d_.
    void load(CrashGuardDecision& decision);
    // A reason this image does not know -- written by a newer image before a
    // rollback -- reads as Other. Done before the copy the write compares
    // with, so a rollback does not write flash at every start.
    void replaceUnknownReasons();
    void takeOverIfConfirmedImage(const StartFacts& facts);
    // True: this start was a fault and was counted.
    bool count(const StartFacts& facts);
    void countFault(ResetReason reason, FaultKind kind);
    void saveIfChanged(const CrashGuardData& stored, CrashGuardDecision& decision);

    ICrashCounterStore& store_;
    IFaultSink&         faults_;
    ForcedSleepState&   forced_;
    CrashGuardData      d_;
};

} // namespace ubisum
