#include "core/loop/TimerTable.h"
#include "core/loop/LoopConfig.h"
#include <gtest/gtest.h>

using namespace ubisum;

TEST(TimerTable, ArmIsExpiredConsume) {
    TimerTableData d;
    TimerTable t{d};
    EXPECT_FALSE(t.isArmed(TimerType::Heartbeat));
    t.arm(TimerType::Heartbeat, 1'000'000);
    EXPECT_TRUE(t.isArmed(TimerType::Heartbeat));

    // Not yet expired well before the deadline.
    EXPECT_FALSE(t.isExpired(TimerType::Heartbeat, 500'000));
    // Expired exactly at the deadline, and a little early within tolerance.
    EXPECT_TRUE(t.isExpired(TimerType::Heartbeat, 1'000'000));
    EXPECT_TRUE(t.isExpired(TimerType::Heartbeat, 1'000'000 - kExpiryToleranceUs));
    EXPECT_FALSE(t.isExpired(TimerType::Heartbeat, 1'000'000 - kExpiryToleranceUs - 1));
}

// The four consume cases of spec section 8.
TEST(TimerTable, ConsumeFourCases) {
    TimerTableData d;
    TimerTable t{d};

    // (1) nothing happened: armed, expired -> true, then freed.
    t.arm(TimerType::Gnss, 1000);
    EXPECT_TRUE(t.disarmIfExpired(TimerType::Gnss, 2000));
    EXPECT_FALSE(t.isArmed(TimerType::Gnss));

    // (2) cancelled: no entry -> false.
    t.arm(TimerType::Gnss, 1000);
    t.cancel(TimerType::Gnss);
    EXPECT_FALSE(t.disarmIfExpired(TimerType::Gnss, 2000));

    // (3) re-armed later, not yet expired -> false.
    t.arm(TimerType::Gnss, 10'000'000);
    EXPECT_FALSE(t.disarmIfExpired(TimerType::Gnss, 2000));
    EXPECT_TRUE(t.isArmed(TimerType::Gnss));  // stays armed

    // (4) re-armed earlier, already expired -> true once.
    t.arm(TimerType::Gnss, 1000);
    EXPECT_TRUE(t.disarmIfExpired(TimerType::Gnss, 2000));
    EXPECT_FALSE(t.disarmIfExpired(TimerType::Gnss, 2000));  // already freed
}

TEST(TimerTable, NextArmedDeadlineIncludesExpired) {
    TimerTableData d;
    TimerTable t{d};
    EXPECT_FALSE(t.nextArmedDeadline().has_value());
    t.arm(TimerType::Heartbeat, 5000);
    t.arm(TimerType::Gnss, 1000);      // earlier, already in the past relative to a later now
    t.arm(TimerType::IncidentTx, 9000);
    auto next = t.nextArmedDeadline();
    ASSERT_TRUE(next.has_value());
    EXPECT_EQ(*next, 1000u);              // earliest, even if expired
    t.cancel(TimerType::Gnss);
    EXPECT_EQ(*t.nextArmedDeadline(), 5000u);
}

TEST(TimerTable, ArmReplacesSameType) {
    TimerTableData d;
    TimerTable t{d};
    t.arm(TimerType::Autosleep, 1'000'000);
    t.arm(TimerType::Autosleep, 8'000'000);   // replaces
    EXPECT_EQ(*t.nextArmedDeadline(), 8'000'000u);
    // Deadlines well above the 50 ms tolerance, so the new one is not yet due.
    EXPECT_FALSE(t.disarmIfExpired(TimerType::Autosleep, 2'000'000));
}

// The machine's and the services' entries share one table (I4).
TEST(TimerTable, ServiceEntriesFollowMachineEntries) {
    TimerTableData d;
    TimerTable t{d};
    EXPECT_EQ(entryId(ServiceTimer::BatteryCheck), kTimerTypeCount);
    t.arm(entryId(ServiceTimer::BatteryCheck), 500);
    t.arm(TimerType::Heartbeat, 900);
    EXPECT_EQ(*t.nextArmedDeadline(), 500u);
    t.cancelAllMachine();
    EXPECT_TRUE(t.isArmed(entryId(ServiceTimer::BatteryCheck)));
    EXPECT_FALSE(t.isArmed(TimerType::Heartbeat));
    t.clear();
    EXPECT_FALSE(t.nextArmedDeadline().has_value());
    EXPECT_EQ(d.formatVersion, kTimerTableFormat);
}
