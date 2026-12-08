// The time of day: the server's time plus the monotonic time since it was
// set; unknown until it is set and after the monotonic clock went back.
#include "core/UtcClock.h"
#include "core/UtcClockState.h"
#include "services/FakeClock.h"
#include <gtest/gtest.h>
#include <cstdint>
#include <limits>

using namespace ubisum;
using namespace ubisum::fakes;

namespace {

constexpr int64_t kServerTime = 1'800'000'000;

struct Fix {
    FakeClock     clock;
    UtcClockState state;
    UtcClock      utc{clock, state};
};

TEST(UtcClock, UnknownBeforeTheServerSetsIt)
{
    Fix f;
    EXPECT_FALSE(f.utc.now().has_value());
}

TEST(UtcClock, TheServerTimeWithAgeZeroRightAfterSetting)
{
    Fix f;
    f.utc.setFromServer(kServerTime);
    const auto now = f.utc.now();
    ASSERT_TRUE(now.has_value());
    EXPECT_EQ(now->unixS, kServerTime);
    EXPECT_EQ(now->syncAgeS, 0u);
}

TEST(UtcClock, AddsTheWholeSecondsSinceSetting)
{
    Fix f;
    f.utc.setFromServer(kServerTime);
    f.clock.advanceS(3600);
    f.clock.now += 999'999;   // Not yet a whole second more.
    const auto now = f.utc.now();
    ASSERT_TRUE(now.has_value());
    EXPECT_EQ(now->unixS, kServerTime + 3600);
    EXPECT_EQ(now->syncAgeS, 3600u);
}

TEST(UtcClock, SettingAgainCountsTheAgeFromTheNewMoment)
{
    Fix f;
    f.utc.setFromServer(kServerTime);
    f.clock.advanceS(500);
    f.utc.setFromServer(kServerTime + 520);
    f.clock.advanceS(10);
    const auto now = f.utc.now();
    ASSERT_TRUE(now.has_value());
    EXPECT_EQ(now->unixS, kServerTime + 530);
    EXPECT_EQ(now->syncAgeS, 10u);
}

TEST(UtcClock, AMonotonicTimeBeforeTheMomentSetIsUnknown)
{
    Fix f;
    f.utc.setFromServer(kServerTime);
    f.clock.now -= 1;
    EXPECT_FALSE(f.utc.now().has_value());
}

TEST(UtcClock, TheAgeSaturates)
{
    Fix f;
    f.utc.setFromServer(kServerTime);
    const uint64_t maxAge = std::numeric_limits<uint32_t>::max();
    f.clock.advanceS(maxAge + 5);
    const auto now = f.utc.now();
    ASSERT_TRUE(now.has_value());
    EXPECT_EQ(now->syncAgeS, std::numeric_limits<uint32_t>::max());
    EXPECT_EQ(now->unixS, kServerTime + static_cast<int64_t>(maxAge + 5));
}

TEST(UtcClock, TheStateIsWhatSurvivesASleep)
{
    Fix f;
    f.utc.setFromServer(kServerTime);
    f.clock.advanceS(60);
    // A deep-sleep wake builds the clock again over the same state.
    const UtcClock again{f.clock, f.state};
    const auto     now = again.now();
    ASSERT_TRUE(now.has_value());
    EXPECT_EQ(now->unixS, kServerTime + 60);
    EXPECT_EQ(now->syncAgeS, 60u);
}

} // namespace
