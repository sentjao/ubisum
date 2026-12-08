// The reply-fault counter over its retained state.
#include "protocol/reply/ReplyFaultCounter.h"
#include <gtest/gtest.h>
#include <limits>

using namespace ubisum::reply;

namespace {

constexpr auto kDigest     = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_DIGEST_MISMATCH;
constexpr auto kServerTime = ubisum_device_protocol_v1_ReplyFaultReason_REPLY_FAULT_REASON_SERVER_TIME_INVALID;

} // namespace

TEST(ReplyFaultCounter, StartsAtZeroWithoutAReason) {
    ReplyFaultState   state;
    ReplyFaultCounter counter(state);
    EXPECT_EQ(counter.count(), 0u);
    EXPECT_FALSE(counter.lastReason());
}

// The reason follows the last fault.
TEST(ReplyFaultCounter, CountsAndKeepsTheLastReason) {
    ReplyFaultState   state;
    ReplyFaultCounter counter(state);
    counter.record(kDigest);
    EXPECT_EQ(counter.count(), 1u);
    EXPECT_EQ(counter.lastReason(), kDigest);
    counter.record(kServerTime);
    EXPECT_EQ(counter.count(), 2u);
    EXPECT_EQ(counter.lastReason(), kServerTime);
}

TEST(ReplyFaultCounter, ResetToZero) {
    ReplyFaultState   state;
    ReplyFaultCounter counter(state);
    counter.record(kDigest);
    counter.record(kDigest);
    counter.record(kServerTime);
    EXPECT_EQ(counter.count(), 3u);
    counter.reset();
    EXPECT_EQ(counter.count(), 0u);
    EXPECT_FALSE(counter.lastReason());
}

TEST(ReplyFaultCounter, StopsAtItsMaximum) {
    ReplyFaultState state;
    state.count = std::numeric_limits<uint32_t>::max();
    ReplyFaultCounter counter(state);
    counter.record(kDigest);
    EXPECT_EQ(counter.count(), std::numeric_limits<uint32_t>::max());
    EXPECT_EQ(counter.lastReason(), kDigest);
}

// The state is the caller's: kept across a sleep (a new counter over the same
// state), fresh after a reset (a new state).
TEST(ReplyFaultCounter, TheStateOutlivesTheCounter) {
    ReplyFaultState state;
    {
        ReplyFaultCounter beforeSleep(state);
        beforeSleep.record(kDigest);
    }
    ReplyFaultCounter afterSleep(state);
    EXPECT_EQ(afterSleep.count(), 1u);
    EXPECT_EQ(afterSleep.lastReason(), kDigest);

    ReplyFaultState   afterReset;
    ReplyFaultCounter fresh(afterReset);
    EXPECT_EQ(fresh.count(), 0u);
}
