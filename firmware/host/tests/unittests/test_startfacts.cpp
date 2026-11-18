#include "core/loop/StartFactsReader.h"
#include "loop/FakeChipStartReasons.h"
#include <gtest/gtest.h>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

struct Fix {
    FakeChipStartReasons chip;
    ForcedSleepData      forced;
    StartFactsReader     reader{chip, forced};
};

constexpr uint32_t kTimerAndMotion =
    static_cast<uint32_t>(WakeReason::Timer) | static_cast<uint32_t>(WakeReason::Motion);

}  // namespace

// What the chip says is passed on as it is.
TEST(StartFacts, ChipFactsPassedOn) {
    Fix f;
    f.chip.reason = ResetReason::DeepSleepWake;
    f.chip.wake = kTimerAndMotion;
    f.chip.image = {9, 8, 7, 6, 5, 4, 3, 2};
    const StartFacts s = f.reader.read();
    EXPECT_EQ(s.wake, kTimerAndMotion);
    EXPECT_EQ(s.image, (ImageFingerprint{9, 8, 7, 6, 5, 4, 3, 2}));
    EXPECT_FALSE(s.imagePendingVerify);
}

TEST(StartFacts, OrdinaryDeepSleepWake) {
    Fix f;
    f.chip.reason = ResetReason::DeepSleepWake;
    f.chip.wake = static_cast<uint32_t>(WakeReason::Timer);
    const StartFacts s = f.reader.read();
    EXPECT_EQ(s.kind, StartKind::DeepSleepWake);
    EXPECT_EQ(s.resetReason, ResetReason::DeepSleepWake);
    EXPECT_FALSE(s.forcedSleepMark);
}

// A wake from a forced sleep is a recovery: the reset path.
TEST(StartFacts, WakeWithTheMarkIsAForcedSleepStart) {
    Fix f;
    f.chip.reason = ResetReason::DeepSleepWake;
    f.forced.mark = true;
    const StartFacts s = f.reader.read();
    EXPECT_EQ(s.kind, StartKind::ColdOrReset);
    EXPECT_EQ(s.resetReason, ResetReason::ForcedSleep);
    EXPECT_TRUE(s.forcedSleepMark);
}

// After any reset the mark in RTC memory means nothing.
TEST(StartFacts, MarkIgnoredAfterAReset) {
    for (ResetReason r : {ResetReason::PowerOn, ResetReason::Panic, ResetReason::Watchdog, ResetReason::Software,
                          ResetReason::Brownout, ResetReason::Other})
    {
        Fix f;
        f.chip.reason = r;
        f.forced.mark = true;
        const StartFacts s = f.reader.read();
        EXPECT_EQ(s.kind, StartKind::ColdOrReset) << resetReasonName(r);
        EXPECT_EQ(s.resetReason, r) << resetReasonName(r);
        EXPECT_FALSE(s.forcedSleepMark) << resetReasonName(r);
    }
}

// A software restart into an image waiting to be confirmed: the OTA reboot.
TEST(StartFacts, SoftwareRestartIntoPendingImageIsOtaReboot) {
    Fix f;
    f.chip.reason = ResetReason::Software;
    f.chip.pendingVerify = true;
    const StartFacts s = f.reader.read();
    EXPECT_EQ(s.kind, StartKind::ColdOrReset);
    EXPECT_EQ(s.resetReason, ResetReason::OtaReboot);
    EXPECT_TRUE(s.imagePendingVerify);
}

TEST(StartFacts, SoftwareRestartOfConfirmedImageStaysSoftware) {
    Fix f;
    f.chip.reason = ResetReason::Software;
    EXPECT_EQ(f.reader.read().resetReason, ResetReason::Software);
}

// A pending image that panics is a panic: the fault is counted.
TEST(StartFacts, PanicOfPendingImageStaysPanic) {
    Fix f;
    f.chip.reason = ResetReason::Panic;
    f.chip.pendingVerify = true;
    const StartFacts s = f.reader.read();
    EXPECT_EQ(s.resetReason, ResetReason::Panic);
    EXPECT_TRUE(s.imagePendingVerify);
}

// The wake mask is the chip's; a pending image after a deep sleep stays a wake.
TEST(StartFacts, PendingImageDoesNotChangeADeepSleepWake) {
    Fix f;
    f.chip.reason = ResetReason::DeepSleepWake;
    f.chip.pendingVerify = true;
    const StartFacts s = f.reader.read();
    EXPECT_EQ(s.kind, StartKind::DeepSleepWake);
    EXPECT_EQ(s.resetReason, ResetReason::DeepSleepWake);
}
