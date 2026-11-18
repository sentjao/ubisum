#include "core/loop/CrashGuard.h"
#include "core/loop/CrashGuardData.h"
#include "loop/FakeCrashCounterStore.h"
#include "loop/FakeFaultSink.h"
#include <gtest/gtest.h>

#include <cstring>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

constexpr ImageFingerprint kImageA = {0xA1, 0xB2, 0xC3, 0xD4, 0x01, 0x02, 0x03, 0x04};
constexpr ImageFingerprint kImageB = {0xB0, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7};

struct Fix {
    FakeCrashCounterStore store;
    FakeFaultSink faults;
    ForcedSleepData fsd;
    ForcedSleepState forced{fsd};
    CrashGuard cg{store, faults, forced};

    // A count of `n` already stored, owned by image A.
    void storeCount(uint8_t n, ImageFingerprint owner = kImageA) {
        CrashGuardData d;
        d.formatMagic = CrashGuard::kFormatMagic;
        d.faultsInRow = n;
        d.ownerImage = owner;
        store.stored = d;
    }
    static StartFacts facts(ResetReason r, ImageFingerprint image = kImageA, bool pending = false) {
        StartFacts f;
        f.resetReason = r;
        f.kind = r == ResetReason::DeepSleepWake ? StartKind::DeepSleepWake : StartKind::ColdOrReset;
        f.image = image;
        f.imagePendingVerify = pending;
        return f;
    }
    // A fresh guard over the same store: the next start.
    bool nextStart(const StartFacts& f) {
        CrashGuard next{store, faults, forced};
        const bool safe = next.onStart(f).safeMode;
        last = next.faultsInRow();
        return safe;
    }
    uint8_t last = 0;
    uint8_t storedCount() const { return store.stored ? store.stored->faultsInRow : 0xEE; }
};

}  // namespace

TEST(CrashGuard, PanicCountsAsFaultAndIsWritten) {
    Fix f;
    f.storeCount(0);
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::Panic)).safeMode);
    EXPECT_EQ(f.cg.faultsInRow(), 1);
    EXPECT_EQ(f.storedCount(), 1);
    EXPECT_EQ(f.faults.count(FaultKind::PanicReset), 1);
}

TEST(CrashGuard, ThreeInARowEnterSafeMode) {
    Fix f;
    EXPECT_FALSE(f.nextStart(Fix::facts(ResetReason::Watchdog)));
    EXPECT_FALSE(f.nextStart(Fix::facts(ResetReason::Panic)));
    EXPECT_TRUE(f.nextStart(Fix::facts(ResetReason::Watchdog)));
    EXPECT_EQ(f.storedCount(), 3);   // written before the safe-mode branch
}

TEST(CrashGuard, OrdinaryDeepSleepWakeResetsCountAndBackoff) {
    Fix f;
    f.storeCount(2);
    f.fsd.backoffStep = 3;
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::DeepSleepWake)).safeMode);
    EXPECT_EQ(f.cg.faultsInRow(), 0);
    EXPECT_EQ(f.storedCount(), 0);
    EXPECT_EQ(f.fsd.backoffStep, 0);
}

// The start after a safe-mode pause is not a fault: one normal attempt with
// the count kept, so the next fault goes back to safe mode at once.
TEST(CrashGuard, WakeAfterSafeModeGetsOneNormalAttempt) {
    Fix f;
    f.storeCount(3);
    EXPECT_FALSE(f.nextStart(Fix::facts(ResetReason::ForcedSleep)));
    EXPECT_EQ(f.last, 3);
    EXPECT_TRUE(f.nextStart(Fix::facts(ResetReason::Panic)));
    EXPECT_EQ(f.last, 4);
}

// A power cycle is not a fault: a normal attempt, not safe mode at once.
TEST(CrashGuard, PowerCycleAtThresholdDoesNotRelockSafeMode) {
    Fix f;
    f.storeCount(3);
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::PowerOn)).safeMode);
    EXPECT_EQ(f.cg.faultsInRow(), 3);
}

TEST(CrashGuard, BrownoutAndSoftwareRestartAreNotFaults) {
    Fix f;
    f.storeCount(1);
    EXPECT_FALSE(f.nextStart(Fix::facts(ResetReason::Brownout)));
    EXPECT_FALSE(f.nextStart(Fix::facts(ResetReason::Software)));
    EXPECT_EQ(f.last, 1);
}

// An OTA reboot is not a fault and does not reset the count either: the new
// image waits to be confirmed and may still be rolled back.
TEST(CrashGuard, OtaRebootKeepsTheCount) {
    Fix f;
    f.storeCount(2);
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::OtaReboot, kImageB, /*pending*/ true)).safeMode);
    EXPECT_EQ(f.cg.faultsInRow(), 2);
    EXPECT_EQ(f.store.stored->ownerImage, kImageA);
    EXPECT_EQ(f.store.saves, 0);
}

TEST(CrashGuard, SameImageKeepsTheCount) {
    Fix f;
    f.storeCount(2, kImageA);
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::PowerOn, kImageA)).safeMode);
    EXPECT_EQ(f.cg.faultsInRow(), 2);
}

// A confirmed image other than the owner takes the count over from zero: two
// faults of the old firmware do not put the new one into safe mode.
TEST(CrashGuard, ConfirmedOtherImageTakesOverWithZero) {
    Fix f;
    f.storeCount(2, kImageA);
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::Panic, kImageB)).safeMode);
    EXPECT_EQ(f.cg.faultsInRow(), 1);   // the new image's own first fault
    ASSERT_TRUE(f.store.stored.has_value());
    EXPECT_EQ(f.store.stored->ownerImage, kImageB);
    EXPECT_EQ(f.store.stored->faultsInRow, 1);
}

TEST(CrashGuard, ImageWaitingToBeConfirmedDoesNotTakeOver) {
    Fix f;
    f.storeCount(2, kImageA);
    EXPECT_TRUE(f.cg.onStart(Fix::facts(ResetReason::Panic, kImageB, /*pending*/ true)).safeMode);
    EXPECT_EQ(f.store.stored->ownerImage, kImageA);
}

// Nothing changed, nothing written: flash is not worn by every start.
TEST(CrashGuard, NormalStartAtZeroWritesNothing) {
    Fix f;
    f.storeCount(0);
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::PowerOn)).safeMode);
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::DeepSleepWake)).safeMode);
    EXPECT_EQ(f.store.saves, 0);
}

TEST(CrashGuard, AbsentRecordStartsFromZeroAndIsWritten) {
    Fix f;
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::PowerOn)).safeMode);
    EXPECT_EQ(f.cg.faultsInRow(), 0);
    ASSERT_TRUE(f.store.stored.has_value());
    EXPECT_EQ(f.store.stored->formatMagic, CrashGuard::kFormatMagic);
    EXPECT_EQ(f.store.stored->ownerImage, kImageA);
    EXPECT_TRUE(f.faults.records.empty());
}

TEST(CrashGuard, ForeignFormatStartsFromZero) {
    Fix f;
    f.storeCount(2);
    f.store.stored->formatMagic = 0x1234;
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::Panic)).safeMode);
    EXPECT_EQ(f.cg.faultsInRow(), 1);
    EXPECT_EQ(f.store.stored->formatMagic, CrashGuard::kFormatMagic);
}

// A write that fails is tried three more times; then an urgent fault with the
// platform's code, and the start goes on with the count in RAM.
TEST(CrashGuard, WriteFailsFourTimesThenUrgentFault) {
    Fix f;
    f.storeCount(0);
    f.store.failWrites = 100;
    f.store.writeError = 0x1105;
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::Panic)).safeMode);
    EXPECT_EQ(f.store.saves, CrashGuard::kWriteAttempts);
    EXPECT_EQ(f.cg.faultsInRow(), 1);
    EXPECT_EQ(f.faults.count(FaultKind::StorageWriteFailed), 1);
    EXPECT_EQ(f.faults.lastDetail(FaultKind::StorageWriteFailed), 0x1105);
    EXPECT_TRUE(isProtectionDegrading(FaultKind::StorageWriteFailed));
}

TEST(CrashGuard, WriteThatSucceedsOnRetryIsNoFault) {
    Fix f;
    f.storeCount(0);
    f.store.failWrites = 3;
    EXPECT_FALSE(f.cg.onStart(Fix::facts(ResetReason::Panic)).safeMode);
    EXPECT_EQ(f.store.saves, 4);
    EXPECT_EQ(f.storedCount(), 1);
    EXPECT_EQ(f.faults.count(FaultKind::StorageWriteFailed), 0);
}

// A store that cannot be read: an urgent fault, the count starts from 0, no
// write and no safe mode, however many faults the start brings.
TEST(CrashGuard, UnreadableStoreGivesUrgentFaultAndNoSafeMode) {
    Fix f;
    f.storeCount(2);
    f.store.loadError = 0x1102;
    EXPECT_FALSE(f.nextStart(Fix::facts(ResetReason::Panic)));
    EXPECT_FALSE(f.nextStart(Fix::facts(ResetReason::Panic)));
    EXPECT_FALSE(f.nextStart(Fix::facts(ResetReason::Panic)));
    EXPECT_EQ(f.store.saves, 0);
    EXPECT_EQ(f.storedCount(), 2);
    EXPECT_EQ(f.faults.count(FaultKind::StorageReadFailed), 3);
    EXPECT_EQ(f.faults.lastDetail(FaultKind::StorageReadFailed), 0x1102);
    EXPECT_TRUE(isProtectionDegrading(FaultKind::StorageReadFailed));
}

// A write that fails does not cancel what the faults decided: a genuine third
// fault in a row enters safe mode by the count in RAM.
TEST(CrashGuard, ThirdFaultWithFailedWriteStillEntersSafeMode) {
    Fix f;
    f.storeCount(2);
    f.store.failWrites = 100;
    f.store.writeError = 0x1105;
    const CrashGuardDecision d = f.cg.onStart(Fix::facts(ResetReason::Panic));
    EXPECT_TRUE(d.safeMode);
    EXPECT_EQ(d.write, CrashGuardDecision::Write::Failed);
    EXPECT_EQ(d.writeError, 0x1105);
    EXPECT_EQ(f.cg.faultsInRow(), 3);
    EXPECT_EQ(f.storedCount(), 2);
    EXPECT_EQ(f.faults.count(FaultKind::StorageWriteFailed), 1);
}

// A third fault in a row whose write succeeds only on a retry: the count
// reaches the threshold in RAM and in the store, safe mode follows, and the
// errors of the failed attempts do not leak into the decision.
TEST(CrashGuard, ThirdFaultWithWriteSucceedingOnRetryEntersSafeMode)
{
    for (int failedWrites = 1; failedWrites < CrashGuard::kWriteAttempts; ++failedWrites)
    {
        SCOPED_TRACE(failedWrites);
        Fix f;
        f.storeCount(2);
        f.store.failWrites = failedWrites;
        f.store.writeError = 0x1105;
        const CrashGuardDecision d = f.cg.onStart(Fix::facts(ResetReason::Panic));
        EXPECT_TRUE(d.safeMode);
        EXPECT_TRUE(d.faulted);
        EXPECT_EQ(d.read, CrashGuardDecision::Read::Found);
        EXPECT_EQ(d.readError, 0);
        EXPECT_EQ(d.write, CrashGuardDecision::Write::Saved);
        EXPECT_EQ(d.writeError, 0);
        EXPECT_EQ(f.cg.faultsInRow(), 3);
        EXPECT_EQ(f.storedCount(), 3);
        EXPECT_EQ(f.store.saves, failedWrites + 1);
        EXPECT_EQ(f.faults.count(FaultKind::StorageWriteFailed), 0);
    }
}

// An unreadable store: the count starts from 0 and this start's fault is
// still counted, but nothing is written and no safe mode follows.
TEST(CrashGuard, UnreadableStoreCountsThisStartButNeverSafeMode) {
    Fix f;
    f.storeCount(2);
    f.store.loadError = 0x1102;
    const CrashGuardDecision d = f.cg.onStart(Fix::facts(ResetReason::Panic));
    EXPECT_FALSE(d.safeMode);
    EXPECT_TRUE(d.faulted);
    EXPECT_EQ(d.read, CrashGuardDecision::Read::Failed);
    EXPECT_EQ(d.readError, 0x1102);
    EXPECT_EQ(d.write, CrashGuardDecision::Write::NotNeeded);
    EXPECT_EQ(f.cg.faultsInRow(), 1);
    EXPECT_EQ(f.store.saves, 0);
    EXPECT_EQ(f.faults.count(FaultKind::PanicReset), 1);
}

// What the decision says about the store, for the start's log line.
TEST(CrashGuard, DecisionTellsWhatWasReadAndWritten) {
    Fix f;
    const CrashGuardDecision first = f.cg.onStart(Fix::facts(ResetReason::PowerOn));
    EXPECT_EQ(first.read, CrashGuardDecision::Read::Absent);
    EXPECT_EQ(first.write, CrashGuardDecision::Write::Saved);   // a new owner is written
    EXPECT_FALSE(first.faulted);

    CrashGuard next{f.store, f.faults, f.forced};
    const CrashGuardDecision second = next.onStart(Fix::facts(ResetReason::PowerOn));
    EXPECT_EQ(second.read, CrashGuardDecision::Read::Found);
    EXPECT_EQ(second.write, CrashGuardDecision::Write::NotNeeded);
}

// The safe-mode pause steps up with every fault in a row beyond the threshold.
TEST(CrashGuard, SafeModePauseStepFollowsTheCount) {
    Fix f;
    f.storeCount(2);
    EXPECT_TRUE(f.cg.onStart(Fix::facts(ResetReason::Panic)).safeMode);
    EXPECT_EQ(f.cg.safeModePauseStep(), 0);
    EXPECT_TRUE(f.nextStart(Fix::facts(ResetReason::Watchdog)));
    CrashGuard again{f.store, f.faults, f.forced};
    EXPECT_TRUE(again.onStart(Fix::facts(ResetReason::Panic)).safeMode);
    EXPECT_EQ(again.safeModePauseStep(), 2);
    EXPECT_EQ(f.fsd.backoffStep, 0);
}

TEST(CrashGuard, SafeModePauseStepAtTheCeilingOfTheCount) {
    Fix f;
    f.storeCount(0xFF);
    EXPECT_TRUE(f.cg.onStart(Fix::facts(ResetReason::Panic)).safeMode);
    EXPECT_EQ(f.cg.faultsInRow(), 0xFF);
    EXPECT_EQ(f.cg.safeModePauseStep(), 0xFF - CrashGuard::kSafeModeThreshold);
    EXPECT_EQ(forcedBackoffUs(f.cg.safeModePauseStep()), forcedBackoffUs(kForcedBackoffCount - 1));
}

// After a rollback the record may name a reason a newer image appended: it
// reads as Other. The copy the write compares with is taken after that, so a
// normal start does not write flash just for the replacement.
TEST(CrashGuard, UnknownStoredReasonReadsAsOtherWithoutAWrite) {
    Fix f;
    f.storeCount(1);
    const auto newer = static_cast<uint8_t>(static_cast<uint8_t>(ResetReason::Other) + 1);
    std::memcpy(&f.store.stored->lastReasons[1], &newer, 1);
    f.store.stored->lastReasons[0] = ResetReason::Panic;
    const int savesBefore = f.store.saves;
    f.cg.onStart(Fix::facts(ResetReason::PowerOn));
    EXPECT_EQ(f.store.saves, savesBefore) << "nothing changed but the replacement";

    f.cg.onStart(Fix::facts(ResetReason::Panic));   // a fault: the count is written
    ASSERT_TRUE(f.store.stored.has_value());
    EXPECT_EQ(f.store.stored->lastReasons[0], ResetReason::Panic);
    EXPECT_EQ(f.store.stored->lastReasons[1], ResetReason::Panic);
    EXPECT_EQ(f.store.stored->lastReasons[2], ResetReason::Other) << "the unknown one, shifted";
}
