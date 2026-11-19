// LoadResult<T>: what each factory gives, and that nothing but a factory can
// build one.
#include "core/LoadResult.h"
#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <type_traits>

using namespace ubisum;

namespace {

struct Record {
    uint32_t magic = 0;
    uint16_t count = 0;
};

} // namespace

TEST(LoadResult, FoundCarriesTheRecordAndNoCode)
{
    const LoadResult<Record> r = LoadResult<Record>::found(Record{0x55AA, 3});
    EXPECT_EQ(r.outcome(), LoadOutcome::Found);
    ASSERT_TRUE(r.value().has_value());
    EXPECT_EQ(r.value()->magic, 0x55AAu);
    EXPECT_EQ(r.value()->count, 3u);
    EXPECT_EQ(r.errorCode(), 0);
}

TEST(LoadResult, AbsentCarriesNeither)
{
    const LoadResult<Record> r = LoadResult<Record>::absent();
    EXPECT_EQ(r.outcome(), LoadOutcome::Absent);
    EXPECT_FALSE(r.value().has_value());
    EXPECT_EQ(r.errorCode(), 0);
}

TEST(LoadResult, FailedCarriesTheCodeAndNoRecord)
{
    const LoadResult<Record> r = LoadResult<Record>::failed(0x1105);
    EXPECT_EQ(r.outcome(), LoadOutcome::Failed);
    EXPECT_FALSE(r.value().has_value());
    EXPECT_EQ(r.errorCode(), 0x1105);
}

// The constructor is private: a Found without a record or a Failed with a
// record cannot be built.
TEST(LoadResult, OnlyTheFactoriesBuildOne)
{
    static_assert(!std::is_constructible_v<LoadResult<Record>, LoadOutcome, std::optional<Record>, int32_t>);
    static_assert(!std::is_default_constructible_v<LoadResult<Record>>);
    SUCCEED();
}
