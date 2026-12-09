// The session's counter of failed exchanges in a row, over its record, and
// the retry ladder.
#include "core/session/RetryLadder.h"
#include "core/session/SessionCounters.h"
#include "services/FakeLog.h"
#include <gtest/gtest.h>
#include <cstring>
#include <limits>

using namespace ubisum;

namespace {

struct Fix {
    SessionCounterData record;
    fakes::FakeLog     log;
    SessionCounters    counters{record, log};
};

} // namespace

// A record that is not valid: garbage after a power loss, another layout, a torn CRC.
TEST(SessionCounters, AnInvalidRecordReadsAsZero) {
    Fix garbage;
    std::memset(static_cast<void*>(&garbage.record), 0xA5, sizeof garbage.record);
    garbage.counters.start();
    EXPECT_EQ(garbage.counters.failedOnNetworkInARow(), 0u);
    EXPECT_EQ(garbage.record.magic, kSessionCounterMagic);
    EXPECT_EQ(garbage.log.lines.size(), 1u);

    Fix torn;
    torn.counters.start();
    torn.counters.failure();
    torn.record.crc ^= 1;
    torn.counters.start();
    EXPECT_EQ(torn.counters.failedOnNetworkInARow(), 0u);
}

// The record kept through a reset: the count goes on from it.
TEST(SessionCounters, AValidRecordIsKept) {
    Fix before;
    before.counters.start();
    before.counters.failure();
    before.counters.failure();

    Fix after;
    after.record = before.record;
    after.counters.start();
    EXPECT_EQ(after.counters.failedOnNetworkInARow(), 2u);
    after.counters.failure();
    EXPECT_EQ(after.counters.failedOnNetworkInARow(), 3u);
}

// A signed answer starts the count again; the count saturates.
TEST(SessionCounters, ResetAndSaturation) {
    Fix f;
    f.counters.start();
    f.counters.failure();
    f.counters.signedAnswer();
    EXPECT_EQ(f.counters.failedOnNetworkInARow(), 0u);

    f.record.failedOnNetworkInARow = std::numeric_limits<uint32_t>::max() - 1;
    f.counters.failure();
    f.counters.failure();
    EXPECT_EQ(f.counters.failedOnNetworkInARow(), std::numeric_limits<uint32_t>::max());

    Fix after;
    after.record = f.record;
    after.counters.start();
    EXPECT_EQ(after.counters.failedOnNetworkInARow(), std::numeric_limits<uint32_t>::max());
}

// 1, 2, 5, 15, 30, 60, 120 min after the 1st ... 7th failure; nothing for 0 and after.
TEST(RetryLadder, TheSteps) {
    constexpr uint64_t kMin = 60'000'000ULL;
    const uint64_t expected[] = {1, 2, 5, 15, 30, 60, 120};
    EXPECT_FALSE(RetryLadder::delayAfter(0));
    for (uint32_t n = 1; n <= 7; ++n)
    {
        EXPECT_EQ(RetryLadder::delayAfter(n), expected[n - 1] * kMin) << "failure " << n;
    }
    EXPECT_FALSE(RetryLadder::delayAfter(8));
    EXPECT_FALSE(RetryLadder::delayAfter(std::numeric_limits<uint32_t>::max()));
}
