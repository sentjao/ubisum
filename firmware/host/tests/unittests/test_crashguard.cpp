#include "core/loop/CrashGuard.h"
#include "core/loop/SourcePorts.h"
#include "LoopFakes.h"
#include <gtest/gtest.h>

using namespace ubisum;

namespace {
struct Fix {
    FaultRecordData rec;
    Breadcrumb crumb;
    FakeCriticalSection cs;
    FakeWakeSignal wake;
    FaultEventPort faultPort{wake};
    FakeRecordLifeCounter lives;
    FakeRandomSource random;
    FaultRecorder fr{rec, crumb, cs, faultPort, lives, random};
    CrashGuardData cgd{CrashGuard::kFormatMagic};
    ForcedSleepData fsd;
    ForcedSleepState forced{fsd};
    CrashGuard cg{cgd, fr, forced};
    StartFacts facts(ResetReason r, bool mark = false) {
        StartFacts f; f.resetReason = r; f.forcedSleepMark = mark; return f;
    }
};
}  // namespace

TEST(CrashGuard, PanicCountsAsFault) {
    Fix f;
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::Panic)));
    EXPECT_EQ(f.cg.faultsInRow(), 1);
    EXPECT_EQ(f.rec.rows[0].kind, FaultKind::PanicReset);
    EXPECT_EQ(f.rec.rows[0].count, 1);
}

TEST(CrashGuard, ThreeInARowEnterSafeMode) {
    Fix f;
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::Watchdog)));
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::Panic)));
    EXPECT_TRUE(f.cg.onStart(f.facts(ResetReason::Watchdog)));  // 3rd -> safe mode
}

TEST(CrashGuard, NormalDeepSleepWakeResets) {
    Fix f;
    f.cgd.faultsInRow = 2;
    f.fsd.backoffStep = 3;
    f.fsd.mark = true;
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::DeepSleepWake, /*mark*/false)));
    EXPECT_EQ(f.cg.faultsInRow(), 0);
    EXPECT_EQ(f.fsd.backoffStep, 0);
    EXPECT_FALSE(f.fsd.mark);
}

TEST(CrashGuard, ForcedWakeDoesNotResetCounter) {
    Fix f;
    f.cgd.faultsInRow = 2;
    // Woke from a forced sleep (mark set): the mark says the last cycle did NOT
    // reach a regular sleep, so the counter must not reset.
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::DeepSleepWake, /*mark*/true)));
    EXPECT_EQ(f.cg.faultsInRow(), 2);
}

TEST(CrashGuard, OtaRebootAndBrownoutAreNotFaults) {
    Fix f;
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::OtaReboot)));
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::Brownout)));
    EXPECT_EQ(f.cg.faultsInRow(), 0);
}

// Spec 12.5 / 15 "safe mode": after safe mode the wake (by timer, mark set) is
// not a fault, so it gets ONE normal attempt; the counter is not reset, so the
// next fault re-enters safe mode at once. Returning on the counter alone would
// lock the device in safe mode forever (review-2 K1).
TEST(CrashGuard, WakeAfterSafeModeGetsOneNormalAttempt) {
    Fix f;
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::Panic)));
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::Panic)));
    EXPECT_TRUE(f.cg.onStart(f.facts(ResetReason::Watchdog)));   // 3rd -> safe mode

    // Wake from the safe-mode pause: forced-sleep mark set, not a fault.
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::DeepSleepWake, /*mark*/true)));
    EXPECT_EQ(f.cg.faultsInRow(), 3);                           // counter NOT reset

    // The normal attempt faults again -> straight back to safe mode.
    EXPECT_TRUE(f.cg.onStart(f.facts(ResetReason::Panic)));
    EXPECT_EQ(f.cg.faultsInRow(), 4);
}

TEST(CrashGuard, ForcedSleepWakeAfterSafeModeAlsoGetsAttempt) {
    Fix f;
    f.cgd.faultsInRow = 3;   // already in the safe-mode band
    // The recovery path can present as ResetReason::ForcedSleep too; it is not a
    // fault, so the attempt is allowed.
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::ForcedSleep)));
    EXPECT_EQ(f.cg.faultsInRow(), 3);
}

TEST(CrashGuard, PowerCycleAtThresholdDoesNotRelockSafeMode) {
    Fix f;
    f.cgd.faultsInRow = 3;
    // A user power-cycle is not a fault: it must get a normal attempt, not an
    // immediate safe mode because the NVS counter is still 3.
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::PowerOn)));
    EXPECT_EQ(f.cg.faultsInRow(), 3);
}

// Every OTA starts the count over: two faults of the old firmware must not put
// the new one into safe mode on its first fault (I7).
TEST(CrashGuard, OtaRebootResetsTheCount) {
    Fix f;
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::Panic)));
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::Panic)));
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::OtaReboot)));
    EXPECT_EQ(f.cg.faultsInRow(), 0);
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::Panic)));   // the new firmware's first fault
}

// A foreign format magic in NVS: start from zero (I7).
TEST(CrashGuard, ForeignFormatStartsFromZero) {
    Fix f;
    f.cgd.formatMagic = 0x1234;
    f.cgd.faultsInRow = 2;
    EXPECT_FALSE(f.cg.onStart(f.facts(ResetReason::Panic)));
    EXPECT_EQ(f.cg.faultsInRow(), 1);
}
